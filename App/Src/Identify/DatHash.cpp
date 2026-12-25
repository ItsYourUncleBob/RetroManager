#include "Identify/DatHash.h"

#include <charconv>

#include "StringUtil.h"

namespace RetroManager
{

std::string DatHash::Hex(std::string_view text, std::size_t minWidth, std::size_t width)
{
    text = GenericData::StringUtil::Trim(text);
    if (text.size() < minWidth || text.size() > width)
        return {};
    std::string result(width - text.size(), '0');
    result.reserve(width);
    for (const char c : text)
    {
        if (c >= '0' && c <= '9')
            result += c;
        else if (c >= 'a' && c <= 'f')
            result += c;
        else if (c >= 'A' && c <= 'F')
            result += static_cast<char>(c - 'A' + 'a');
        else
            return {};
    }
    return result;
}

std::string DatHash::Crc32(std::string_view text)
{
    return Hex(text, 1, 8);
}

std::string DatHash::Md5(std::string_view text)
{
    return Hex(text, 32, 32);
}

std::string DatHash::Sha1(std::string_view text)
{
    return Hex(text, 40, 40);
}

long long DatHash::Size(std::string_view text)
{
    text = GenericData::StringUtil::Trim(text);
    long long value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc() || end != text.data() + text.size() || value < 0)
        return -1;
    return value;
}

} // namespace RetroManager
