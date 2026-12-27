#include "Scraper/LaunchBox/LaunchBoxNameKey.h"

#include <cstdint>
#include <vector>

namespace RetroManager
{

namespace
{

// UTF-8 to code points. A byte that does not start a valid sequence is kept as the code point 0xDC00 + byte (a lone low surrogate, which
// no valid text holds), so that encoding gives the same byte back.
std::vector<std::uint32_t> Decode(std::string_view text)
{
    std::vector<std::uint32_t> out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size())
    {
        const auto byte = static_cast<unsigned char>(text[i]);
        std::size_t length = 0;
        std::uint32_t code = 0;
        if (byte < 0x80)
        {
            length = 1;
            code = byte;
        }
        else if (byte >= 0xC2 && byte <= 0xDF)
        {
            length = 2;
            code = byte & 0x1Fu;
        }
        else if (byte >= 0xE0 && byte <= 0xEF)
        {
            length = 3;
            code = byte & 0x0Fu;
        }
        else if (byte >= 0xF0 && byte <= 0xF4)
        {
            length = 4;
            code = byte & 0x07u;
        }
        bool valid = length != 0 && i + length <= text.size();
        for (std::size_t k = 1; valid && k < length; ++k)
        {
            const auto next = static_cast<unsigned char>(text[i + k]);
            if ((next & 0xC0) != 0x80)
                valid = false;
            else
                code = (code << 6) | (next & 0x3Fu);
        }
        if (valid && ((length == 3 && code < 0x800) || (length == 4 && (code < 0x10000 || code > 0x10FFFF)) || (code >= 0xD800 && code <= 0xDFFF)))
            valid = false;
        if (!valid)
        {
            out.push_back(0xDC00u + byte);
            ++i;
            continue;
        }
        out.push_back(code);
        i += length;
    }
    return out;
}

void Encode(const std::vector<std::uint32_t>& codes, std::string& out)
{
    for (const std::uint32_t code : codes)
    {
        if (code >= 0xDC80 && code <= 0xDCFF)
            out += static_cast<char>(code - 0xDC00u);
        else if (code < 0x80)
            out += static_cast<char>(code);
        else if (code < 0x800)
        {
            out += static_cast<char>(0xC0 | (code >> 6));
            out += static_cast<char>(0x80 | (code & 0x3F));
        }
        else if (code < 0x10000)
        {
            out += static_cast<char>(0xE0 | (code >> 12));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (code & 0x3F));
        }
        else
        {
            out += static_cast<char>(0xF0 | (code >> 18));
            out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (code & 0x3F));
        }
    }
}

std::uint32_t LowerCode(std::uint32_t c)
{
    if (c < 0x80)
        return c >= 'A' && c <= 'Z' ? c + 32 : c;
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7)
        return c + 32;
    if (c >= 0x100 && c <= 0x137)
        return c % 2 == 0 ? c + 1 : c;
    if (c >= 0x139 && c <= 0x148)
        return c % 2 == 1 ? c + 1 : c;
    if (c >= 0x14A && c <= 0x177)
        return c % 2 == 0 ? c + 1 : c;
    if (c == 0x178)
        return 0xFF;
    if (c >= 0x179 && c <= 0x17E)
        return c % 2 == 1 ? c + 1 : c;
    if (c >= 0x391 && c <= 0x3A9 && c != 0x3A2)
        return c + 32;
    if (c >= 0x410 && c <= 0x42F)
        return c + 32;
    if (c >= 0x400 && c <= 0x40F)
        return c + 80;
    // Roman numeral forms, circled and full-width Latin letters (they occur in game names).
    if (c == 0x186)
        return 0x254;
    if (c >= 0x1E00 && c <= 0x1E95)
        return c % 2 == 0 ? c + 1 : c;
    if (c >= 0x1EA0 && c <= 0x1EFF)
        return c % 2 == 0 ? c + 1 : c;
    if (c >= 0x2160 && c <= 0x216F)
        return c + 16;
    if (c >= 0x24B6 && c <= 0x24CF)
        return c + 26;
    if (c >= 0xFF21 && c <= 0xFF3A)
        return c + 32;
    return c;
}

// The text in lower case. The capital I with a dot (U+0130) becomes "i" and a combining dot above, as the full case mapping of Qt gave.
void LowerAll(std::vector<std::uint32_t>& text)
{
    std::vector<std::uint32_t> lowered;
    lowered.reserve(text.size());
    for (const std::uint32_t c : text)
    {
        if (c == 0x130)
        {
            lowered.push_back('i');
            lowered.push_back(0x307);
        }
        else
            lowered.push_back(LowerCode(c));
    }
    text = std::move(lowered);
}

// What QChar::isSpace says (the characters QString::simplified and trimmed treat as white space).
bool IsSpace(std::uint32_t c)
{
    return c == ' ' || (c >= 0x09 && c <= 0x0D) || c == 0x85 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 ||
           c == 0x202F || c == 0x205F || c == 0x3000;
}

void TrimEnd(std::vector<std::uint32_t>& text)
{
    while (!text.empty() && IsSpace(text.back()))
        text.pop_back();
}

} // namespace

std::string LaunchBoxNameKey::Normalise(std::string_view utf8, bool* strippedParenSuffix)
{
    if (strippedParenSuffix != nullptr)
        *strippedParenSuffix = false;
    std::vector<std::uint32_t> text = Decode(utf8);
    LowerAll(text);
    std::size_t first = 0;
    while (first < text.size() && IsSpace(text[first]))
        ++first;
    text.erase(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(first));
    TrimEnd(text);

    // The old regular expression \s*\([^)]*\)\s*$ applied again and again: the text ends in ')' and the group starts at the first '(' after
    // the previous ')'.
    for (;;)
    {
        TrimEnd(text);
        if (text.empty() || text.back() != ')')
            break;
        const std::size_t close = text.size() - 1;
        std::size_t scan = close;
        while (scan > 0 && text[scan - 1] != ')')
            --scan;
        std::size_t open = scan;
        while (open < close && text[open] != '(')
            ++open;
        if (open >= close)
            break;
        text.resize(open);
        TrimEnd(text);
        if (strippedParenSuffix != nullptr)
            *strippedParenSuffix = true;
    }

    std::vector<std::uint32_t> simple;
    simple.reserve(text.size());
    bool pendingSpace = false;
    for (std::uint32_t c : text)
    {
        if (c == ':' || c == '!' || c == '?' || c == ';' || c == ',')
            c = ' ';
        if (IsSpace(c))
        {
            pendingSpace = !simple.empty();
            continue;
        }
        if (pendingSpace)
            simple.push_back(' ');
        pendingSpace = false;
        simple.push_back(c);
    }
    std::string result;
    result.reserve(utf8.size());
    Encode(simple, result);
    return result;
}

std::string LaunchBoxNameKey::GameKey(std::string_view platform, std::string_view normalisedName)
{
    std::string key;
    key.reserve(platform.size() + 1 + normalisedName.size());
    key += platform;
    key += '|';
    key += normalisedName;
    return key;
}

std::string LaunchBoxNameKey::Lower(std::string_view utf8)
{
    std::vector<std::uint32_t> codes = Decode(utf8);
    LowerAll(codes);
    std::string result;
    Encode(codes, result);
    return result;
}

std::string LaunchBoxNameKey::RomBaseName(std::string_view romPath)
{
    const std::size_t slash = romPath.find_last_of("/\\");
    std::string_view name = slash == std::string_view::npos ? romPath : romPath.substr(slash + 1);
    const std::size_t dot = name.find('.');
    if (dot != std::string_view::npos)
        name = name.substr(0, dot);
    return Lower(name);
}

} // namespace RetroManager
