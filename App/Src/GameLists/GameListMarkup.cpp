#include "GameLists/GameListMarkup.h"

#include <algorithm>
#include <format>
#include <string>

#include "StringUtil.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::StringUtil;

namespace
{

constexpr std::string_view Bom = "\xEF\xBB\xBF";

void Content(GameListElement& element, std::size_t end)
{
    element.blank = false;
    element.lastContentEnd = end;
}

std::unexpected<Error> Fail(std::string_view bytes, std::size_t at, std::string_view what)
{
    const auto line = std::ranges::count(bytes.substr(0, std::min(at, bytes.size())), '\n') + 1;
    return std::unexpected(Error(std::format("line {}: {}", line, what)));
}

} // namespace

std::expected<void, Error> GameListMarkup::CheckEncoding(std::string_view bytes)
{
    if (!StringUtil::IsValidUtf8(bytes) || bytes.find('\0') != std::string_view::npos)
        return std::unexpected(Error("the list is not UTF-8"));
    if (bytes.starts_with(Bom))
        bytes.remove_prefix(Bom.size());
    if (!bytes.starts_with("<?xml"))
        return {};
    const std::string declaration = StringUtil::ToLowerAscii(bytes.substr(0, bytes.find("?>")));
    const std::size_t at = declaration.find("encoding");
    if (at == std::string::npos)
        return {};
    const std::size_t open = declaration.find_first_of("\"'", at);
    if (open != std::string::npos && declaration.compare(open + 1, 5, "utf-8") == 0 && open + 6 < declaration.size() && declaration[open + 6] == declaration[open])
        return {};
    return std::unexpected(Error("the list declares an encoding other than UTF-8"));
}

std::expected<std::vector<GameListElement>, Error> GameListMarkup::Scan(std::string_view bytes)
{
    std::vector<GameListElement> elements;
    std::vector<std::size_t> open;
    std::size_t at = bytes.starts_with(Bom) ? Bom.size() : 0;
    while (at < bytes.size())
    {
        if (bytes[at] != '<')
        {
            std::size_t next = bytes.find('<', at);
            if (next == std::string_view::npos)
                next = bytes.size();
            std::size_t last = next;
            while (last > at && IsSpace(bytes[last - 1]))
                --last;
            if (last > at)
            {
                if (open.empty())
                    return Fail(bytes, at, "text outside the root element");
                Content(elements[open.back()], last);
            }
            at = next;
            continue;
        }
        const std::string_view rest = bytes.substr(at);
        if (rest.starts_with("<!--") || rest.starts_with("<![CDATA[") || rest.starts_with("<?"))
        {
            const std::string_view close = rest.starts_with("<!--") ? "-->" : rest.starts_with("<?") ? "?>" : "]]>";
            const std::size_t found = bytes.find(close, at + 2);
            if (found == std::string_view::npos)
                return Fail(bytes, at, "a comment, CDATA section or instruction does not end");
            if (!open.empty())
                Content(elements[open.back()], found + close.size());
            else if (close == "]]>")
                return Fail(bytes, at, "CDATA outside the root element");
            at = found + close.size();
            continue;
        }
        if (rest.starts_with("<!"))
            return Fail(bytes, at, "a document type declaration is not supported");
        const bool closing = rest.starts_with("</");
        std::size_t nameEnd = at + (closing ? 2 : 1);
        const std::size_t nameStart = nameEnd;
        while (nameEnd < bytes.size() && !IsSpace(bytes[nameEnd]) && bytes[nameEnd] != '/' && bytes[nameEnd] != '>' && bytes[nameEnd] != '<')
            ++nameEnd;
        if (nameEnd == nameStart)
            return Fail(bytes, at, "a tag without a name");
        std::size_t tagEnd = nameEnd;
        char quote = 0;
        while (tagEnd < bytes.size() && (quote != 0 || (bytes[tagEnd] != '>' && bytes[tagEnd] != '<')))
        {
            if (quote != 0)
                quote = bytes[tagEnd] == quote ? 0 : quote;
            else if (bytes[tagEnd] == '"' || bytes[tagEnd] == '\'')
                quote = bytes[tagEnd];
            ++tagEnd;
        }
        if (tagEnd >= bytes.size() || bytes[tagEnd] != '>')
            return Fail(bytes, at, "a tag does not end");
        ++tagEnd;
        const std::string name = StringUtil::ToLowerAscii(bytes.substr(nameStart, nameEnd - nameStart));
        if (closing)
        {
            if (open.empty())
                return Fail(bytes, at, "an end tag without a start tag");
            GameListElement& element = elements[open.back()];
            if (bytes.substr(element.start + 1, element.nameEnd - element.start - 1) != bytes.substr(nameStart, nameEnd - nameStart))
                return Fail(bytes, at, "the end tag does not match the start tag");
            element.contentEnd = at;
            element.end = tagEnd;
            open.pop_back();
            if (!open.empty())
                elements[open.back()].lastContentEnd = tagEnd;
            at = tagEnd;
            continue;
        }
        GameListElement element;
        element.name = name;
        element.start = at;
        element.nameEnd = nameEnd;
        element.tagEnd = tagEnd;
        element.lastContentEnd = tagEnd;
        element.selfClosing = bytes[tagEnd - 2] == '/';
        if (open.empty())
        {
            if (!elements.empty())
                return Fail(bytes, at, "more than one root element");
        }
        else
        {
            GameListElement& parent = elements[open.back()];
            parent.children.push_back(elements.size());
            Content(parent, tagEnd);
        }
        if (element.selfClosing)
            element.contentEnd = element.end = tagEnd;
        else
            open.push_back(elements.size());
        elements.push_back(std::move(element));
        at = tagEnd;
    }
    if (!open.empty())
        return Fail(bytes, bytes.size(), "an element does not end");
    if (elements.empty())
        return Fail(bytes, 0, "there is no root element");
    if (elements.front().name != "gamelist")
        return Fail(bytes, elements.front().start, "the root element is not <gameList>");
    return elements;
}

} // namespace RetroManager
