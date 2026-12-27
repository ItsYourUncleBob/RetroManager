#pragma once

#include <string>
#include <string_view>

namespace RetroManager
{

// URL helpers for ScreenScraper. Its URLs carry devid, devpassword, ssid and sspassword as query parameters, so a URL is never
// shown, logged or stored as it is: it goes through Redacted first. No instances.
class ScreenScraperUrl
{
public:
    ScreenScraperUrl() = delete;

    // The text with the four credential parameters (devid, devpassword, ssid, sspassword; name compared without regard to case)
    // removed, together with the "&" or "?" that joined them to the rest. The other parameters are kept. Works on a URL and on any text
    // that holds one, such as an error message or a JSON string: a parameter ends at "&", white space, a quote, "<" or ">".
    [[nodiscard]] static std::string Redacted(std::string_view text);

    // True when the text still holds one of the four parameters (the check Redacted makes true for its result is "false").
    [[nodiscard]] static bool HasCredentialParameter(std::string_view text);

    // Percent-encodes UTF-8 text for a query value: letters, digits and "-._~" stay, everything else becomes %XX. extraSafe lists
    // more characters that stay as they are.
    [[nodiscard]] static std::string Encode(std::string_view value, std::string_view extraSafe = {});

    // Appends "name=value" to url, with "?" or "&" as needed. The value is encoded (see Encode).
    static void AppendParameter(std::string& url, std::string_view name, std::string_view value, std::string_view extraSafe = {});
};

} // namespace RetroManager
