#include "GameLists/GameListHashEditor.h"

#include <algorithm>
#include <format>
#include <map>

#include "GameLists/GameListMarkup.h"
#include "GameLists/GameListReader.h"

namespace RetroManager
{

using GenericData::Error;

namespace
{

// The <game> elements, in file order.
std::vector<std::size_t> Games(const std::vector<GameListElement>& elements)
{
    std::vector<std::size_t> games;
    for (const std::size_t child : elements.front().children)
    {
        if (elements[child].name == "game")
            games.push_back(child);
    }
    return games;
}

// The children of the entry with this name.
std::vector<const GameListElement*> Fields(const std::vector<GameListElement>& elements, std::size_t game, std::string_view name)
{
    std::vector<const GameListElement*> fields;
    for (const std::size_t child : elements[game].children)
    {
        if (elements[child].name == name)
            fields.push_back(&elements[child]);
    }
    return fields;
}

bool Needs(const std::vector<GameListElement>& elements, std::size_t game, std::string_view name)
{
    return std::ranges::all_of(Fields(elements, game, name), [](const GameListElement* field) { return field->blank; });
}

bool IsHex(std::string_view value, std::size_t length)
{
    return value.size() == length && std::ranges::all_of(value, [](char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'); });
}

// A replacement of `length` bytes at `offset`.
struct Edit
{
    std::size_t offset = 0;
    std::size_t length = 0;
    std::string text;
};

// The bytes without the named fields of the filled entries and the white space before each.
std::string Strip(std::string_view bytes, const std::vector<GameListElement>& elements, std::span<const GameListHashFill> fills)
{
    const std::vector<std::size_t> games = Games(elements);
    std::vector<std::pair<std::size_t, std::size_t>> cuts;
    for (const GameListHashFill& fill : fills)
    {
        for (const auto& [name, value] : {std::pair<std::string_view, const std::string*>{"crc32", &fill.crc32}, {"md5", &fill.md5}})
        {
            if (value->empty())
                continue;
            for (const GameListElement* field : Fields(elements, games[fill.game], name))
            {
                std::size_t start = field->start;
                while (start > 0 && GameListMarkup::IsSpace(bytes[start - 1]))
                    --start;
                cuts.emplace_back(start, field->end);
            }
        }
    }
    std::ranges::sort(cuts);
    std::string result;
    std::size_t at = 0;
    for (const auto& [start, end] : cuts)
    {
        if (start >= at)
            result += bytes.substr(at, start - at);
        at = std::max(at, end);
    }
    result += bytes.substr(at);
    return result;
}

} // namespace

std::expected<std::vector<GameListHashEntry>, Error> GameListHashEditor::Read(std::string_view bytes)
{
    if (const std::expected<void, Error> encoding = GameListMarkup::CheckEncoding(bytes); !encoding)
        return std::unexpected(encoding.error());
    const std::expected<GameListResult, Error> list = GameListReader::LoadText(bytes);
    if (!list)
        return std::unexpected(list.error());
    const std::expected<std::vector<GameListElement>, Error> elements = GameListMarkup::Scan(bytes);
    if (!elements)
        return std::unexpected(elements.error());
    const std::vector<std::size_t> games = Games(*elements);
    if (games.size() != list->list.games.size())
        return std::unexpected(Error("the entries of the list cannot be told apart"));
    std::vector<GameListHashEntry> entries;
    entries.reserve(games.size());
    for (std::size_t i = 0; i < games.size(); ++i)
    {
        entries.push_back(GameListHashEntry{list->list.games[i].romPath, Needs(*elements, games[i], "crc32"),
                                            Needs(*elements, games[i], "md5")});
    }
    return entries;
}

std::expected<std::string, Error> GameListHashEditor::Fill(std::string_view bytes, std::span<const GameListHashFill> fills)
{
    if (const auto read = Read(bytes); !read)
        return std::unexpected(read.error());
    const std::expected<std::vector<GameListElement>, Error> elements = GameListMarkup::Scan(bytes);
    if (!elements)
        return std::unexpected(elements.error());
    const std::vector<std::size_t> games = Games(*elements);
    std::map<std::size_t, const GameListHashFill*> seen;
    std::vector<Edit> edits;
    for (const GameListHashFill& fill : fills)
    {
        if (fill.game >= games.size() || !seen.emplace(fill.game, &fill).second)
            return std::unexpected(Error(std::format("there is no entry {} to fill, or it is named twice", fill.game)));
        if ((!fill.crc32.empty() && !IsHex(fill.crc32, 8)) || (!fill.md5.empty() && !IsHex(fill.md5, 32)))
            return std::unexpected(Error("a checksum is not upper-case hex"));
        const GameListElement& game = (*elements)[games[fill.game]];
        std::string added;
        for (const auto& [name, value] : {std::pair<std::string_view, const std::string*>{"crc32", &fill.crc32}, {"md5", &fill.md5}})
        {
            if (value->empty())
                continue;
            if (!Needs(*elements, games[fill.game], name))
                return std::unexpected(Error(std::format("<{}> of entry {} is not empty", name, fill.game)));
            const std::vector<const GameListElement*> fields = Fields(*elements, games[fill.game], name);
            if (!fields.empty())
            {
                const GameListElement& field = *fields.front();
                const std::string_view raw = bytes.substr(field.start + 1, field.nameEnd - field.start - 1);
                if (field.selfClosing)
                {
                    std::size_t from = field.end - 2;
                    while (GameListMarkup::IsSpace(bytes[from - 1]))
                        --from;
                    edits.push_back(Edit{from, field.end - from, std::format(">{}</{}>", *value, raw)});
                }
                else
                    edits.push_back(Edit{field.tagEnd, field.contentEnd - field.tagEnd, *value});
                continue;
            }
            if (game.children.empty())
                return std::unexpected(Error(std::format("entry {} has no elements", fill.game)));
            const GameListElement& anchor = (*elements)[game.children.back()];
            const std::size_t newline = bytes.rfind('\n', anchor.start);
            std::string separator;
            if (newline != std::string_view::npos)
            {
                const std::string_view indent = bytes.substr(newline + 1, anchor.start - newline - 1);
                if (std::ranges::all_of(indent, GameListMarkup::IsSpace))
                {
                    separator = newline > 0 && bytes[newline - 1] == '\r' ? "\r\n" : "\n";
                    separator += indent;
                }
            }
            added += std::format("{0}<{1}>{2}</{1}>", separator, name, *value);
        }
        if (!added.empty())
            edits.push_back(Edit{game.lastContentEnd, 0, std::move(added)});
    }
    // Back to front, so that the offsets stay good.
    std::ranges::sort(edits, std::ranges::greater{}, &Edit::offset);
    std::string result(bytes);
    for (const Edit& edit : edits)
        result.replace(edit.offset, edit.length, edit.text);
    if (const std::expected<void, Error> checked = Check(bytes, result, fills); !checked)
        return std::unexpected(checked.error());
    return result;
}

std::expected<void, Error> GameListHashEditor::Check(std::string_view before, std::string_view after, std::span<const GameListHashFill> fills)
{
    const std::expected<GameListResult, Error> oldList = GameListReader::LoadText(before);
    const std::expected<GameListResult, Error> newList = GameListReader::LoadText(after);
    const std::expected<std::vector<GameListElement>, Error> oldElements = GameListMarkup::Scan(before);
    const std::expected<std::vector<GameListElement>, Error> newElements = GameListMarkup::Scan(after);
    if (!oldList || !newList || !oldElements || !newElements)
        return std::unexpected(Error("check failed: the new list does not parse"));
    const std::vector<GameListEntry>& oldGames = oldList->list.games;
    const std::vector<GameListEntry>& newGames = newList->list.games;
    if (oldGames.size() != newGames.size() || oldList->list.folders.size() != newList->list.folders.size()
        || Games(*oldElements).size() != oldGames.size() || Games(*newElements).size() != newGames.size())
        return std::unexpected(Error("check failed: the entries changed"));
    for (std::size_t i = 0; i < oldGames.size(); ++i)
    {
        if (oldGames[i].romPath != newGames[i].romPath)
            return std::unexpected(Error("check failed: the entries changed their order"));
    }
    for (const GameListHashFill& fill : fills)
    {
        if (fill.game >= newGames.size() || (!fill.crc32.empty() && newGames[fill.game].crc32 != fill.crc32)
            || (!fill.md5.empty() && newGames[fill.game].md5 != fill.md5))
            return std::unexpected(Error("check failed: a value is not in the new list"));
    }
    if (Strip(before, *oldElements, fills) != Strip(after, *newElements, fills))
        return std::unexpected(Error("check failed: more than the filled fields changed"));
    return {};
}

} // namespace RetroManager
