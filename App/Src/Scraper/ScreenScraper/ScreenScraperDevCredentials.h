#pragma once

#include <cstddef>
#include <string>

namespace RetroManager
{

// RetroManager's own ScreenScraper developer id and password (the application's, not the person's login). The values are not in
// the repository: Tools/MakeDevCredentials.ps1 writes them, lightly obfuscated, into ScreenScraperDevCredentials.local.h, which git
// ignores and which this class includes when it exists (see ScreenScraperDevCredentials.local.h.example). A build without that file
// still works; ScreenScraper is then reported as not configured. No instances.
class ScreenScraperDevCredentials
{
public:
    ScreenScraperDevCredentials() = delete;

    // Empty when this build has no developer credentials.
    [[nodiscard]] static std::string DevId();
    [[nodiscard]] static std::string DevPassword();
    // True when both are present.
    [[nodiscard]] static bool IsConfigured();

    // Undoes the single-byte XOR of the generated header. Public so a test can check it with made-up arrays.
    [[nodiscard]] static std::string Decode(const unsigned char* data, std::size_t length, unsigned char key);
};

} // namespace RetroManager
