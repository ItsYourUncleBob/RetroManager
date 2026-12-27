#include "Scraper/ScreenScraper/ScreenScraperDevCredentials.h"

// ScreenScraperDevCredentials.local.h is written by Tools/MakeDevCredentials.ps1 and never committed. Without it the arrays below are
// empty and the class reports that it is not configured. (MSVC has no zero-size arrays: the placeholder byte is never read, the
// length constants are 0.)
#if __has_include("ScreenScraperDevCredentials.local.h")
#include "ScreenScraperDevCredentials.local.h"
#else
namespace
{
inline const unsigned char kDevIdXor[] = {0x00};
inline const unsigned char kDevPasswordXor[] = {0x00};
inline const std::size_t kDevIdXorLen = 0;
inline const std::size_t kDevPasswordXorLen = 0;
inline const unsigned char kXorKey = 0;
} // namespace
#endif

namespace RetroManager
{

// This is obfuscation, not encryption: it only keeps the values out of a plain scan of the program file.
std::string ScreenScraperDevCredentials::Decode(const unsigned char* data, std::size_t length, unsigned char key)
{
    std::string text(length, '\0');
    for (std::size_t i = 0; i < length; ++i)
        text[i] = static_cast<char>(data[i] ^ key);
    return text;
}

std::string ScreenScraperDevCredentials::DevId()
{
    return Decode(kDevIdXor, kDevIdXorLen, kXorKey);
}

std::string ScreenScraperDevCredentials::DevPassword()
{
    return Decode(kDevPasswordXor, kDevPasswordXorLen, kXorKey);
}

bool ScreenScraperDevCredentials::IsConfigured()
{
    return kDevIdXorLen > 0 && kDevPasswordXorLen > 0;
}

} // namespace RetroManager
