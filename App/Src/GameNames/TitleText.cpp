#include "GameNames/TitleText.h"

#include <array>
#include <cstdint>

namespace RetroManager
{

namespace
{

// U+00C0 to U+00FF: the base letter of the accented letters; a space where the character has no decomposition (the ligatures, the stroke
// letters, the signs).
constexpr std::string_view Latin1Table =
    "AAAAAA CEEEEIIII NOOOOO  UUUUY  "
    "aaaaaa ceeeeiiii nooooo  uuuuy y";
static_assert(Latin1Table.size() == 64);

// U+0100 to U+017F.
constexpr std::string_view LatinExtendedATable =
    "AaAaAa"
    "CcCcCcCc"
    "Dd"
    "  "
    "EeEeEeEeEe"
    "GgGgGgGg"
    "Hh  "
    "IiIiIiIiI "
    "  "
    "Jj"
    "Kk"
    " "
    "LlLlLlLl  "
    "NnNnNn"
    "n"
    "  "
    "OoOoOo"
    "  "
    "RrRrRr"
    "SsSsSsSs"
    "TtTt  "
    "UuUuUuUuUuUu"
    "WwYyY"
    "ZzZzZz"
    "s";
static_assert(LatinExtendedATable.size() == 128);

// Decodes one UTF-8 character at `pos`; 0xFFFFFFFF for invalid bytes (the position then moves one byte).
std::uint32_t Decode(std::string_view text, std::size_t& pos)
{
    const std::uint8_t lead = static_cast<std::uint8_t>(text[pos]);
    std::size_t length = 0;
    std::uint32_t code = 0;
    if (lead < 0x80)
    {
        ++pos;
        return lead;
    }
    if ((lead & 0xE0) == 0xC0)
    {
        length = 2;
        code = lead & 0x1F;
    }
    else if ((lead & 0xF0) == 0xE0)
    {
        length = 3;
        code = lead & 0x0F;
    }
    else if ((lead & 0xF8) == 0xF0)
    {
        length = 4;
        code = lead & 0x07;
    }
    else
    {
        ++pos;
        return 0xFFFFFFFFu;
    }
    if (pos + length > text.size())
    {
        ++pos;
        return 0xFFFFFFFFu;
    }
    for (std::size_t i = 1; i < length; ++i)
    {
        if ((static_cast<std::uint8_t>(text[pos + i]) & 0xC0) != 0x80)
        {
            ++pos;
            return 0xFFFFFFFFu;
        }
        code = (code << 6) | (static_cast<std::uint8_t>(text[pos + i]) & 0x3F);
    }
    pos += length;
    return code;
}

bool IsAlnum(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

} // namespace

std::string TitleText::Lower(std::string_view text)
{
    std::string result(text);
    for (char& c : result)
    {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return result;
}

std::string TitleText::Fold(std::string_view utf8)
{
    std::string result;
    result.reserve(utf8.size() + 8);
    std::size_t pos = 0;
    while (pos < utf8.size())
    {
        const std::uint32_t code = Decode(utf8, pos);
        char c = ' ';
        if (code < 0x80)
            c = static_cast<char>(code);
        else if (code >= 0xC0 && code <= 0xFF)
            c = Latin1Table[code - 0xC0];
        else if (code >= 0x100 && code <= 0x17F)
            c = LatinExtendedATable[code - 0x100];
        else if (code >= 0x300 && code <= 0x36F)
            continue; // a combining mark
        else if (code == 0x2019)
            continue; // the typographic apostrophe is removed like the plain one
        if (c == '\'')
            continue;
        if (c == '&')
        {
            result += " and ";
            continue;
        }
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
        result += c;
    }
    return result;
}

std::string TitleText::RemoveBrackets(std::string_view text)
{
    std::string result;
    result.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const char c = text[i];
        if (c == '(' || c == '[' || c == '{')
        {
            const std::size_t close = text.find_first_of(")]}", i + 1);
            if (close != std::string_view::npos)
            {
                result += ' ';
                i = close;
                continue;
            }
        }
        result += c;
    }
    return result;
}

std::vector<std::string> TitleText::SplitWords(std::string_view folded)
{
    std::vector<std::string> words;
    std::size_t i = 0;
    while (i < folded.size())
    {
        while (i < folded.size() && !IsAlnum(folded[i]))
            ++i;
        const std::size_t start = i;
        while (i < folded.size() && IsAlnum(folded[i]))
            ++i;
        if (i > start)
            words.emplace_back(folded.substr(start, i - start));
    }
    return words;
}

std::string TitleText::NormalizeName(std::string_view utf8)
{
    std::string text = Fold(utf8);
    // Trailing "(...)" groups, with the space before them: "\s*\([^)]*\)\s*$", repeated.
    for (;;)
    {
        std::size_t end = text.size();
        while (end > 0 && IsSpace(text[end - 1]))
            --end;
        if (end == 0 || text[end - 1] != ')')
            break;
        // The group starts at the first '(' after the previous ')' (the regex's [^)]* may contain '(').
        const std::size_t previousClose = end >= 2 ? text.rfind(')', end - 2) : std::string::npos;
        const std::size_t open = text.find('(', previousClose == std::string::npos ? 0 : previousClose + 1);
        if (open == std::string::npos || open >= end - 1)
            break;
        text.erase(open);
    }
    std::string result;
    for (const std::string& word : SplitWords(text))
    {
        if (!result.empty())
            result += ' ';
        result += word;
    }
    return result;
}

} // namespace RetroManager
