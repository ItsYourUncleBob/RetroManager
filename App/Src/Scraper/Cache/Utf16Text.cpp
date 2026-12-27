#include "Scraper/Cache/Utf16Text.h"

#include <cstdint>

namespace RetroManager
{

namespace
{

void AppendCodePoint(std::string& out, std::uint32_t cp)
{
    if (cp < 0x80)
        out += static_cast<char>(cp);
    else if (cp < 0x800)
    {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
    else if (cp < 0x10000)
    {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
    else
    {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

bool IsContinuation(unsigned char c)
{
    return (c & 0xC0) == 0x80;
}

// Decodes the sequence at text[i]; returns its length and the code point (a surrogate 0xD800..0xDFFF for a three-byte WTF-8 sequence), or
// length 1 and 0xFFFD for a bad byte.
std::size_t DecodeAt(std::string_view text, std::size_t i, std::uint32_t& cp)
{
    const unsigned char c = static_cast<unsigned char>(text[i]);
    const std::size_t left = text.size() - i;
    cp = 0xFFFD;
    if (c < 0x80)
    {
        cp = c;
        return 1;
    }
    if (c >= 0xC2 && c <= 0xDF && left >= 2 && IsContinuation(static_cast<unsigned char>(text[i + 1])))
    {
        cp = ((c & 0x1Fu) << 6) | (static_cast<unsigned char>(text[i + 1]) & 0x3Fu);
        return 2;
    }
    if (c >= 0xE0 && c <= 0xEF && left >= 3 && IsContinuation(static_cast<unsigned char>(text[i + 1])) &&
        IsContinuation(static_cast<unsigned char>(text[i + 2])))
    {
        const std::uint32_t value = ((c & 0x0Fu) << 12) | ((static_cast<unsigned char>(text[i + 1]) & 0x3Fu) << 6) |
                                    (static_cast<unsigned char>(text[i + 2]) & 0x3Fu);
        if (value >= 0x800)
        {
            cp = value;
            return 3;
        }
    }
    if (c >= 0xF0 && c <= 0xF4 && left >= 4 && IsContinuation(static_cast<unsigned char>(text[i + 1])) &&
        IsContinuation(static_cast<unsigned char>(text[i + 2])) && IsContinuation(static_cast<unsigned char>(text[i + 3])))
    {
        const std::uint32_t value = ((c & 0x07u) << 18) | ((static_cast<unsigned char>(text[i + 1]) & 0x3Fu) << 12) |
                                    ((static_cast<unsigned char>(text[i + 2]) & 0x3Fu) << 6) | (static_cast<unsigned char>(text[i + 3]) & 0x3Fu);
        if (value >= 0x10000 && value <= 0x10FFFF)
        {
            cp = value;
            return 4;
        }
    }
    return 1;
}

std::uint32_t UnitAt(std::string_view bytes, std::size_t index)
{
    return (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[index * 2])) << 8) | static_cast<unsigned char>(bytes[index * 2 + 1]);
}

void AppendUnit(std::string& out, std::uint32_t unit)
{
    out += static_cast<char>(unit >> 8);
    out += static_cast<char>(unit & 0xFF);
}

} // namespace

std::string Utf16Text::FromUtf16BigEndian(std::string_view bytes)
{
    std::string text;
    text.reserve(bytes.size() / 2);
    const std::size_t units = bytes.size() / 2;
    for (std::size_t i = 0; i < units; ++i)
    {
        const std::uint32_t unit = UnitAt(bytes, i);
        if (unit >= 0xD800 && unit <= 0xDBFF && i + 1 < units)
        {
            const std::uint32_t low = UnitAt(bytes, i + 1);
            if (low >= 0xDC00 && low <= 0xDFFF)
            {
                AppendCodePoint(text, 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00));
                ++i;
                continue;
            }
        }
        AppendCodePoint(text, unit);
    }
    return text;
}

void Utf16Text::AppendUtf16BigEndian(std::string& out, std::string_view text)
{
    std::size_t i = 0;
    while (i < text.size())
    {
        std::uint32_t cp = 0;
        i += DecodeAt(text, i, cp);
        if (cp >= 0x10000)
        {
            const std::uint32_t v = cp - 0x10000;
            AppendUnit(out, 0xD800 + (v >> 10));
            AppendUnit(out, 0xDC00 + (v & 0x3FF));
        }
        else
            AppendUnit(out, cp);
    }
}

std::size_t Utf16Text::Utf16ByteLength(std::string_view text)
{
    std::size_t units = 0;
    std::size_t i = 0;
    while (i < text.size())
    {
        std::uint32_t cp = 0;
        i += DecodeAt(text, i, cp);
        units += cp >= 0x10000 ? 2 : 1;
    }
    return units * 2;
}

} // namespace RetroManager
