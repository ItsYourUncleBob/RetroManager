#include "Curation/ListFileReader.h"

#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <set>

#include "GameNames/TitleText.h"
#include "Path.h"

namespace RetroManager
{

namespace
{

void AppendUtf8(std::string& text, std::uint32_t code)
{
    if (code < 0x80)
        text += static_cast<char>(code);
    else if (code < 0x800)
    {
        text += static_cast<char>(0xC0 | (code >> 6));
        text += static_cast<char>(0x80 | (code & 0x3F));
    }
    else if (code < 0x10000)
    {
        text += static_cast<char>(0xE0 | (code >> 12));
        text += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
        text += static_cast<char>(0x80 | (code & 0x3F));
    }
    else
    {
        text += static_cast<char>(0xF0 | (code >> 18));
        text += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
        text += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
        text += static_cast<char>(0x80 | (code & 0x3F));
    }
}

bool IsValidUtf8(std::string_view text)
{
    std::size_t i = 0;
    while (i < text.size())
    {
        const auto lead = static_cast<std::uint8_t>(text[i]);
        std::size_t extra = 0;
        if (lead < 0x80)
            extra = 0;
        else if ((lead & 0xE0) == 0xC0 && lead >= 0xC2)
            extra = 1;
        else if ((lead & 0xF0) == 0xE0)
            extra = 2;
        else if ((lead & 0xF8) == 0xF0 && lead <= 0xF4)
            extra = 3;
        else
            return false;
        for (std::size_t k = 1; k <= extra; ++k)
        {
            if (i + k >= text.size() || (static_cast<std::uint8_t>(text[i + k]) & 0xC0) != 0x80)
                return false;
        }
        i += extra + 1;
    }
    return true;
}

// Windows-1252 for 0x80 to 0x9F (0 where the code page has no character).
constexpr std::uint16_t Windows1252[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                                           0x2039, 0x0152, 0,      0x017D, 0,      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                                           0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};

std::string FromWindows1252(std::string_view bytes)
{
    std::string text;
    for (const char c : bytes)
    {
        const auto byte = static_cast<std::uint8_t>(c);
        if (byte >= 0x80 && byte <= 0x9F)
            AppendUtf8(text, Windows1252[byte - 0x80] != 0 ? Windows1252[byte - 0x80] : 0xFFFD);
        else
            AppendUtf8(text, byte);
    }
    return text;
}

std::string FromUtf16(std::string_view bytes, bool bigEndian)
{
    std::string text;
    const std::size_t count = bytes.size() / 2;
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto a = static_cast<std::uint8_t>(bytes[2 * i]);
        const auto b = static_cast<std::uint8_t>(bytes[2 * i + 1]);
        std::uint32_t unit = bigEndian ? static_cast<std::uint32_t>((a << 8) | b) : static_cast<std::uint32_t>((b << 8) | a);
        if (unit >= 0xD800 && unit < 0xDC00 && i + 1 < count)
        {
            const auto c = static_cast<std::uint8_t>(bytes[2 * i + 2]);
            const auto d = static_cast<std::uint8_t>(bytes[2 * i + 3]);
            const std::uint32_t low = bigEndian ? static_cast<std::uint32_t>((c << 8) | d) : static_cast<std::uint32_t>((d << 8) | c);
            if (low >= 0xDC00 && low < 0xE000)
            {
                unit = 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00);
                ++i;
            }
        }
        AppendUtf8(text, unit);
    }
    return text;
}

std::string_view Trim(std::string_view text)
{
    while (!text.empty() && TitleText::IsSpace(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && TitleText::IsSpace(text.back()))
        text.remove_suffix(1);
    return text;
}

} // namespace

ListFile ListFileReader::Parse(std::string_view bytes)
{
    ListFile file;
    std::string converted;
    std::string_view text = bytes;
    if (bytes.starts_with("\xEF\xBB\xBF"))
    {
        text.remove_prefix(3);
        file.encoding = "UTF-8 (with BOM)";
    }
    else if (bytes.starts_with("\xFF\xFE") || bytes.starts_with("\xFE\xFF"))
    {
        converted = FromUtf16(bytes.substr(2), bytes[0] == '\xFE');
        text = converted;
        file.encoding = "UTF-16";
    }
    else if (IsValidUtf8(bytes))
        file.encoding = "UTF-8";
    else
    {
        converted = FromWindows1252(bytes);
        text = converted;
        file.encoding = "Windows-1252";
    }

    std::set<std::string> seen;
    std::size_t lineNumber = 0;
    std::size_t pos = 0;
    while (pos <= text.size())
    {
        std::size_t end = text.find_first_of("\r\n", pos);
        if (end == std::string_view::npos)
            end = text.size();
        const std::string_view raw = text.substr(pos, end - pos);
        const bool atEnd = end >= text.size();
        // CRLF is one line break.
        pos = end + ((!atEnd && text[end] == '\r' && end + 1 < text.size() && text[end + 1] == '\n') ? 2 : 1);
        if (atEnd && raw.empty())
            break;
        ++lineNumber;
        const std::string_view line = Trim(raw);
        if (line.empty())
        {
            ++file.blankLines;
            continue;
        }
        if (line.front() == '#')
        {
            ++file.commentLines;
            continue;
        }
        ListFileEntry entry;
        entry.text = std::string(line);
        entry.line = lineNumber;
        std::size_t start = 0;
        while (start <= line.size())
        {
            std::size_t colon = line.find(':', start);
            if (colon == std::string_view::npos)
                colon = line.size();
            const std::string_view part = Trim(line.substr(start, colon - start));
            if (!part.empty())
                entry.aliases.emplace_back(part);
            start = colon + 1;
        }
        if (entry.aliases.empty())
        {
            ++file.emptyEntries;
            continue;
        }
        std::string identity;
        for (const std::string& alias : entry.aliases)
        {
            identity += TitleText::Lower(alias);
            identity += '\n';
        }
        if (!seen.insert(identity).second)
        {
            ++file.duplicateLines;
            continue;
        }
        file.entries.push_back(std::move(entry));
    }
    return file;
}

std::expected<ListFile, GenericData::Error> ListFileReader::Read(const std::filesystem::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    if (!stream)
        return std::unexpected(GenericData::Error(std::format("cannot open the list file {}", GenericData::Path::ToNativeUtf8(file))));
    const std::string bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    if (stream.bad())
        return std::unexpected(GenericData::Error(std::format("cannot read the list file {}", GenericData::Path::ToNativeUtf8(file))));
    return Parse(bytes);
}

} // namespace RetroManager
