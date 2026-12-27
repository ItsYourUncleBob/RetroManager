#pragma once

#include <expected>
#include <string_view>
#include <vector>

#include "JsonValue.h"
#include "Scraper/ScreenScraper/ScreenScraperError.h"
#include "Scraper/ScreenScraper/ScreenScraperGameInfo.h"
#include "Scraper/ScreenScraper/ScreenScraperSystemInfo.h"
#include "Scraper/ScreenScraper/ScreenScraperUserInfo.h"

namespace RetroManager
{

// Reads the JSON answers of ScreenScraper (wire format: Docs/Design/ScreenScraper.md). The failure of each call is ParseError when the
// text is not the JSON that was expected (the caller then classifies the body, which may be a plain-text error with HTTP 200), and for
// a game NotFound when the answer is well formed but names no game. Numbers may come as numbers or as strings. No instances.
class ScreenScraperParser
{
public:
    ScreenScraperParser() = delete;

    [[nodiscard]] static std::expected<ScreenScraperUserInfo, ScreenScraperError> ParseUserInfo(std::string_view body);
    // scrubbedJson of the result is left empty: the client fills it.
    [[nodiscard]] static std::expected<ScreenScraperGameInfo, ScreenScraperError> ParseGameInfo(std::string_view body);
    [[nodiscard]] static std::expected<std::vector<ScreenScraperSystemInfo>, ScreenScraperError> ParseSystemList(std::string_view body);

    // The name to show from a "noms" value, which is an array of {region, text} (games), an object keyed by language such as nom_eu
    // (systems) or a string. Prefers the regions wor, us, eu, ss, else the first.
    [[nodiscard]] static std::string LocalizedName(const GenericData::JsonValue* names);
};

} // namespace RetroManager
