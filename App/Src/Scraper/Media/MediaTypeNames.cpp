#include "Scraper/Media/MediaTypeNames.h"

#include <cctype>

#include "Scraper/Cache/CacheEnumNames.h"

namespace RetroManager
{

namespace
{

bool IsUpper(char c)
{
    return std::isupper(static_cast<unsigned char>(c)) != 0;
}

bool IsLower(char c)
{
    return std::islower(static_cast<unsigned char>(c)) != 0;
}

bool IsDigit(char c)
{
    return std::isdigit(static_cast<unsigned char>(c)) != 0;
}

} // namespace

std::string MediaTypeNames::Words(std::string_view name)
{
    std::string result;
    result.reserve(name.size() + 6);
    for (std::size_t i = 0; i < name.size(); ++i)
    {
        const char c = name[i];
        if (i > 0)
        {
            const char before = name[i - 1];
            const bool nextIsLower = i + 1 < name.size() && IsLower(name[i + 1]);
            const bool split = ((IsUpper(c) || IsDigit(c)) && IsLower(before)) || (IsUpper(c) && IsUpper(before) && nextIsLower);
            if (split)
                result += ' ';
        }
        result += c;
    }
    return result;
}

std::string MediaTypeNames::Display(GameImageMediaType type)
{
    return Words(CacheEnumNames::GameMediaType(static_cast<std::int32_t>(type)));
}

std::string MediaTypeNames::Display(SystemImageMediaType type)
{
    return Words(CacheEnumNames::SystemMediaType(static_cast<std::int32_t>(type)));
}

std::string MediaTypeNames::SourceAndRegion(MediaSource source, std::string_view region)
{
    std::string text;
    switch (source)
    {
    case MediaSource::ScreenScraper: text = "ScreenScraper"; break;
    case MediaSource::LaunchBox: text = "LaunchBox"; break;
    case MediaSource::Local: text = "Local"; break;
    case MediaSource::Pixelcade: text = "Pixelcade"; break;
    default: text = "Unknown"; break;
    }
    if (region.empty())
        return text;
    std::string shown(region);
    if (shown.size() <= 3)
        for (char& c : shown)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return text + " (" + shown + ")";
}

} // namespace RetroManager
