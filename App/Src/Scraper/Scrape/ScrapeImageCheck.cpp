#include "Scraper/Scrape/ScrapeImageCheck.h"

#include <cctype>
#include <string>

namespace RetroManager
{

bool ScrapeImageCheck::LooksLikeValidImage(std::string_view data)
{
    if (data.size() < 16)
        return false;
    constexpr std::string_view png("\x89PNG\r\n\x1a\n", 8);
    if (data.starts_with(png))
        return true;
    if (data.starts_with(std::string_view("\xff\xd8\xff", 3)))
        return true;
    if (data.starts_with("GIF8") || data.starts_with("BM"))
        return true;
    return data.starts_with("RIFF") && data.substr(8, 4) == "WEBP";
}

bool ScrapeImageCheck::LooksLikeValidSvg(std::string_view data)
{
    if (data.size() < 32)
        return false;
    return data.substr(0, 512).find("<svg") != std::string_view::npos;
}

bool ScrapeImageCheck::IsNoMediaSentinel(std::string_view data)
{
    std::size_t begin = 0;
    std::size_t end = data.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(data[begin])))
        ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(data[end - 1])))
        --end;
    constexpr std::string_view word = "NOMEDIA";
    if (end - begin != word.size())
        return false;
    for (std::size_t i = 0; i < word.size(); ++i)
        if (std::toupper(static_cast<unsigned char>(data[begin + i])) != word[i])
            return false;
    return true;
}

} // namespace RetroManager
