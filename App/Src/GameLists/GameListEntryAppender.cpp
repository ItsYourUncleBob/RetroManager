#include "GameLists/GameListEntryAppender.h"

#include <algorithm>
#include <format>
#include <unordered_set>

#include "GameLists/GameListMarkup.h"
#include "GameLists/GameListReader.h"
#include "Import/ImportScanMerge.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::StringUtil;

namespace
{

// How the list is written.
struct Layout
{
    std::string newline = "\n";
    std::string gameIndent = "\t";
    std::string childIndent = "\t\t";
};

std::string Escape(std::string_view text)
{
    std::string result;
    for (const char c : text)
    {
        if (c == '&')
            result += "&amp;";
        else if (c == '<')
            result += "&lt;";
        else if (c == '>')
            result += "&gt;";
        else if (static_cast<unsigned char>(c) >= 0x20)
            result += c;
    }
    return result;
}

// The white space in front of the element on its line; nothing when something else stands before it.
bool IndentOf(std::string_view bytes, std::size_t start, std::string& indent)
{
    const std::size_t newline = bytes.rfind('\n', start);
    if (newline == std::string_view::npos)
        return false;
    const std::string_view before = bytes.substr(newline + 1, start - newline - 1);
    if (!std::ranges::all_of(before, GameListMarkup::IsSpace))
        return false;
    indent = before;
    return true;
}

// The entries, each with `layout` line ends; `oneLine` writes them without any white space.
std::string Block(std::span<const GameListNewEntry> entries, const Layout& layout, bool oneLine)
{
    const std::string newline = oneLine ? "" : layout.newline;
    const std::string outer = oneLine ? "" : layout.gameIndent;
    const std::string inner = oneLine ? "" : layout.childIndent;
    std::string block;
    for (const GameListNewEntry& entry : entries)
    {
        block += outer + "<game>" + newline;
        block += std::format("{}<path>{}</path>{}", inner, Escape(entry.path), newline);
        block += std::format("{}<name>{}</name>{}", inner, Escape(entry.name), newline);
        if (!entry.crc32.empty())
            block += std::format("{}<crc32>{}</crc32>{}", inner, Escape(entry.crc32), newline);
        if (!entry.md5.empty())
            block += std::format("{}<md5>{}</md5>{}", inner, Escape(entry.md5), newline);
        block += outer + "</game>" + newline;
    }
    return block;
}

Layout LayoutOf(std::string_view bytes, const std::vector<GameListElement>& elements)
{
    Layout layout;
    if (bytes.find("\r\n") != std::string_view::npos)
        layout.newline = "\r\n";
    // The last <game> (else the last <folder>) shows the indentation.
    const GameListElement* model = nullptr;
    for (const std::size_t child : elements.front().children)
    {
        const GameListElement& element = elements[child];
        if (element.name == "game" || (element.name == "folder" && (model == nullptr || model->name != "game")))
            model = &element;
    }
    if (model == nullptr || !IndentOf(bytes, model->start, layout.gameIndent))
        return layout;
    layout.childIndent = layout.gameIndent + layout.gameIndent;
    if (!model->children.empty())
        static_cast<void>(IndentOf(bytes, elements[model->children.front()].start, layout.childIndent));
    return layout;
}

std::expected<void, Error> Check(std::string_view before, std::string_view after, std::span<const GameListNewEntry> entries, bool closedRoot)
{
    const std::expected<GameListResult, Error> oldList = GameListReader::LoadText(before);
    const std::expected<GameListResult, Error> newList = GameListReader::LoadText(after);
    const std::expected<std::vector<GameListElement>, Error> scanned = GameListMarkup::Scan(after);
    if (!oldList || !newList || !scanned)
        return std::unexpected(Error("check failed: the new list does not parse"));
    const std::vector<GameListEntry>& oldGames = oldList->list.games;
    const std::vector<GameListEntry>& newGames = newList->list.games;
    if (newGames.size() != oldGames.size() + entries.size() || newList->list.folders.size() != oldList->list.folders.size())
        return std::unexpected(Error("check failed: the entries changed"));
    for (std::size_t i = 0; i < oldGames.size(); ++i)
    {
        if (oldGames[i].romPath != newGames[i].romPath || oldGames[i].name != newGames[i].name)
            return std::unexpected(Error("check failed: an old entry changed"));
    }
    // One block was put in and nothing else changed.
    if (!closedRoot)
    {
        if (after.size() < before.size())
            return std::unexpected(Error("check failed: the list got shorter"));
        const std::size_t added = after.size() - before.size();
        std::size_t head = 0;
        while (head < before.size() && before[head] == after[head])
            ++head;
        std::size_t tail = 0;
        while (tail < before.size() && before[before.size() - 1 - tail] == after[after.size() - 1 - tail])
            ++tail;
        if (head + tail < before.size() || added == 0)
            return std::unexpected(Error("check failed: more than the new entries changed"));
    }
    return {};
}

} // namespace

std::expected<std::string, Error> GameListEntryAppender::Append(std::string_view bytes, std::span<const GameListNewEntry> entries)
{
    if (const std::expected<void, Error> encoding = GameListMarkup::CheckEncoding(bytes); !encoding)
        return std::unexpected(encoding.error());
    const std::expected<std::vector<GameListElement>, Error> elements = GameListMarkup::Scan(bytes);
    if (!elements)
        return std::unexpected(elements.error());
    if (entries.empty())
        return std::string(bytes);
    const GameListElement& root = elements->front();
    const Layout layout = LayoutOf(bytes, *elements);
    std::string result(bytes);
    if (root.selfClosing)
    {
        std::size_t from = root.end - 2;
        while (GameListMarkup::IsSpace(bytes[from - 1]))
            --from;
        const std::string_view name = bytes.substr(root.start + 1, root.nameEnd - root.start - 1);
        result.replace(from, root.end - from, std::format(">{}{}</{}>", layout.newline, Block(entries, layout, false), name));
    }
    else
    {
        // At the start of the line of the end tag; else right before it.
        std::size_t line = root.contentEnd;
        while (line > root.tagEnd && (bytes[line - 1] == ' ' || bytes[line - 1] == '\t'))
            --line;
        if (bytes[line - 1] == '\n')
            result.insert(line, Block(entries, layout, false));
        else if (bytes.find('\n') != std::string_view::npos)
            result.insert(root.contentEnd, layout.newline + Block(entries, layout, false));
        else
            result.insert(root.contentEnd, Block(entries, layout, true));
    }
    if (const std::expected<void, Error> checked = Check(bytes, result, entries, root.selfClosing); !checked)
        return std::unexpected(checked.error());
    return result;
}

std::string GameListEntryAppender::NewList(std::span<const GameListNewEntry> entries)
{
    return "<?xml version=\"1.0\"?>\n<gameList>\n" + Block(entries, Layout(), false) + "</gameList>\n";
}

std::expected<std::vector<GameListNewEntry>, Error> GameListEntryAppender::NotListed(std::string_view bytes, std::span<const GameListNewEntry> entries)
{
    std::unordered_set<std::string> listed;
    if (!bytes.empty())
    {
        if (const std::expected<void, Error> encoding = GameListMarkup::CheckEncoding(bytes); !encoding)
            return std::unexpected(encoding.error());
        const std::expected<GameListResult, Error> list = GameListReader::LoadText(bytes);
        if (!list)
            return std::unexpected(list.error());
        for (const std::vector<GameListEntry>* all : {&list->list.games, &list->list.folders})
        {
            for (const GameListEntry& entry : *all)
                listed.insert(StringUtil::ToLowerAscii(ImportScanMerge::CoverKey(entry.romPath)));
        }
    }
    std::vector<GameListNewEntry> missing;
    for (const GameListNewEntry& entry : entries)
    {
        if (listed.insert(StringUtil::ToLowerAscii(ImportScanMerge::CoverKey(entry.path))).second)
            missing.push_back(entry);
    }
    return missing;
}

} // namespace RetroManager
