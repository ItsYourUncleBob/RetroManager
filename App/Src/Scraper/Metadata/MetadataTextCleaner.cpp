#include "Scraper/Metadata/MetadataTextCleaner.h"

#include <charconv>
#include <cstdint>

namespace RetroManager
{

namespace
{

void AppendUtf8(std::string& out, std::uint32_t code)
{
    if (code < 0x80)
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

// The text of one entity (what is between '&' and ';'), appended decoded; false when it is not one this knows.
bool Decode(std::string_view entity, std::string& out)
{
    if (entity == "amp")
        out += '&';
    else if (entity == "lt")
        out += '<';
    else if (entity == "gt")
        out += '>';
    else if (entity == "quot")
        out += '"';
    else if (entity == "apos")
        out += '\'';
    else if (entity == "nbsp")
        AppendUtf8(out, 0xA0);
    else if (entity.size() >= 2 && entity[0] == '#')
    {
        std::uint32_t code = 0;
        const bool hex = entity[1] == 'x' || entity[1] == 'X';
        const std::string_view digits = entity.substr(hex ? 2 : 1);
        if (digits.empty())
            return false;
        const auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), code, hex ? 16 : 10);
        if (ec != std::errc() || end != digits.data() + digits.size() || code == 0 || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF))
            return false;
        AppendUtf8(out, code);
    }
    else
        return false;
    return true;
}

} // namespace

std::string MetadataTextCleaner::DecodeEntities(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == '&')
        {
            const std::size_t end = text.find(';', i + 1);
            // An entity is short; a '&' with no ';' near is a plain ampersand.
            if (end != std::string_view::npos && end - i <= 10 && Decode(text.substr(i + 1, end - i - 1), out))
            {
                i = end;
                continue;
            }
        }
        out += text[i];
    }
    return out;
}

std::string MetadataTextCleaner::Clean(std::string_view text)
{
    const std::string decoded = DecodeEntities(text);
    std::string out;
    out.reserve(decoded.size());
    for (std::size_t i = 0; i < decoded.size(); ++i)
    {
        const char c = decoded[i];
        if (c == '\r')
        {
            out += '\n';
            if (i + 1 < decoded.size() && decoded[i + 1] == '\n')
                ++i;
        }
        else if (static_cast<unsigned char>(c) < 0x20 && c != '\n' && c != '\t')
            continue;
        else
            out += c;
    }
    const auto isSpace = [](char c) { return c == ' ' || c == '\t' || c == '\n'; };
    std::size_t begin = 0;
    std::size_t end = out.size();
    while (begin < end && isSpace(out[begin]))
        ++begin;
    while (end > begin && isSpace(out[end - 1]))
        --end;
    return out.substr(begin, end - begin);
}

} // namespace RetroManager
