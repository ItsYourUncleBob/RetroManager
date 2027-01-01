#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

#include "Error.h"
#include "Scraper/Scrape/ScrapeResult.h"
#include "Scraper/Scrape/ScreenScraperCacheFill.h"

namespace RetroManager
{

// The report of a scrape (the old WriteScrapeReport): a plain text summary of what a run did, with the games that need a look. It never holds
// a credential: the texts of failures are made safe where they are made.
class ScrapeReport
{
public:
    ScrapeReport() = delete;

    static constexpr std::string_view FileName = "ScrapeReport.txt";

    // The text. `title` names the run ("Scrape", "ScreenScraper cache fill"); `generated` is the time text (ISO), given by the caller so the
    // text is the same for the same input. Games whose slots were all satisfied without work are left out of the detail.
    [[nodiscard]] static std::string Text(const ScrapeRunResult& run, std::string_view projectName, std::string_view generated);

    // The report of a ScreenScraper cache fill. It is written only when there are games marked as not a game to name, so that a fill with nothing to
    // say leaves the report of the last scrape in place.
    [[nodiscard]] static std::string FillText(const ScreenScraperCacheFillResult& fill, std::string_view projectName, std::string_view generated);

    // Writes <projectFolder>/ScrapeReport.txt atomically (a crash leaves the old report or the new one).
    [[nodiscard]] static std::expected<std::filesystem::path, GenericData::Error> Write(const std::filesystem::path& projectFolder, std::string_view text);
};

} // namespace RetroManager
