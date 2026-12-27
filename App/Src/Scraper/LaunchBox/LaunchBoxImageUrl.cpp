#include "Scraper/LaunchBox/LaunchBoxImageUrl.h"

#include "Scraper/LaunchBox/LaunchBoxFiles.h"

namespace RetroManager
{

std::string LaunchBoxImageUrl::Build(std::string_view fileName)
{
    static constexpr char Hex[] = "0123456789ABCDEF";
    std::string url = LaunchBoxFiles::ImageBaseUrl;
    for (const char c : fileName)
    {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' || c == '~';
        if (plain)
        {
            url += c;
            continue;
        }
        const auto byte = static_cast<unsigned char>(c);
        url += '%';
        url += Hex[byte >> 4];
        url += Hex[byte & 0x0F];
    }
    return url;
}

} // namespace RetroManager
