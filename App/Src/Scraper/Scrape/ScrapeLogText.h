#pragma once

#include <string>
#include <string_view>

#include "Scraper/Scrape/ScrapeResult.h"
#include "Scraper/Scrape/ScrapeResultApplier.h"
#include "Scraper/Scrape/ScreenScraperCacheFill.h"

namespace RetroManager
{

// The text a scraping command writes to the Output panel: the summary first, then the failures (capped), the notes of the run and what the
// project received. Lines that start with "  failed:" and "  skipped:" are shown as warnings by RetroJobLog. Nothing here holds a credential: the
// texts of the failures are made safe where they are made. No instances.
class ScrapeLogText
{
public:
    ScrapeLogText() = delete;

    // The most failure lines of one run; the rest is counted.
    static constexpr std::size_t MaxLoggedFailures = 200;
    // The most notes of one run.
    static constexpr std::size_t MaxLoggedNotes = 50;

    // "Scrape Project: 75 images: 5 downloaded (1.2 MB), 6 from cache, 1 not found, 0 failed; ScreenScraper: ...; 20.6 s", with ", cancelled" when
    // the run was.
    [[nodiscard]] static std::string Headline(std::string_view command, const ScrapeRunResult& run);
    // The whole text: the headline, "  failed:" lines, "  note:" lines, and what the project received (`applied` may be null: nothing was applied).
    [[nodiscard]] static std::string Scrape(std::string_view command, const ScrapeRunResult& run, const ScrapeApplyReport* applied, std::string_view reportFile);

    // `reportFile` names the report when the fill wrote one (it does only when there are games to name); empty: it did not.
    [[nodiscard]] static std::string Fill(std::string_view command, const ScreenScraperCacheFillResult& fill, const ScrapeApplyReport* applied,
                                          std::string_view reportFile = {});

    // What the status bar shows: the headline without the notes.
    [[nodiscard]] static std::string StatusLine(std::string_view command, const ScrapeRunResult& run);
    // "3 Pixelcade marquees to review: Scrape > Review Pixelcade Matches..." (text only: the command is the way to look at them); empty when none.
    [[nodiscard]] static std::string PixelcadeReviewHint(const ScrapeRunResult& run);
    [[nodiscard]] static std::string FillStatusLine(std::string_view command, const ScreenScraperCacheFillResult& fill);

    // The images that a run put in place (what the undo step is named after): downloaded, found in the cache, a system's image, a static file.
    [[nodiscard]] static std::size_t ImageCount(const ScrapeRunResult& run);
};

} // namespace RetroManager