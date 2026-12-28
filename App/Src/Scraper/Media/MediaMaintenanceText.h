#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Scraper/Media/MediaCacheVerifier.h"
#include "Scraper/Scrape/ScrapeResult.h"
#include "Scraper/Scrape/ScrapeResultApplier.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"

namespace RetroManager
{

// What Re-evaluate Best Matches did, counted from the run.
struct ReevaluateSummary
{
    // The slots the run looked at (the snapshot's slots).
    std::size_t looked = 0;
    // A different picture won: the node was replaced.
    std::size_t changed = 0;
    // The pick stays the best.
    std::size_t stayed = 0;
    // Of `stayed`: a record is pinned for the slot, so it was not ranked again.
    std::size_t pinned = 0;
    // Not run (cancelled, a source that is not supported).
    std::size_t skipped = 0;
    std::size_t failed = 0;
    // The slots left out because their node is locked.
    std::size_t locked = 0;
};

// The text of the maintenance commands (Re-evaluate Best Matches, Verify Media Cache): what goes to the Output panel and the status bar. The
// text of a failure never holds a credential (the engine makes them safe). Lines that start with "  failed:" and "  skipped:" are shown as warnings
// by RetroJobLog. No instances.
class MediaMaintenanceText
{
public:
    MediaMaintenanceText() = delete;

    // The most dangling nodes listed by name; the rest is counted.
    static constexpr std::size_t MaxListedNodes = 50;

    [[nodiscard]] static ReevaluateSummary Summarize(const ScrapeRunResult& run, const ScrapeSnapshot& snapshot);
    // "Re-evaluate Best Matches: 12 slots looked at: 3 changed, 8 stayed (2 pinned), 1 skipped; 4 locked slots were not touched; 1.2 s".
    [[nodiscard]] static std::string ReevaluateStatus(std::string_view command, const ReevaluateSummary& summary, bool cancelled);
    // The status and the notes of the run and of the apply.
    [[nodiscard]] static std::string Reevaluate(std::string_view command, const ScrapeRunResult& run, const ReevaluateSummary& summary,
                                                const ScrapeApplyReport* applied);

    // The confirmation question of Verify Media Cache.
    [[nodiscard]] static std::string VerifyQuestion(std::size_t records);
    // "Verify Media Cache: 1,200 records checked, 14 removed, 1,186 kept".
    [[nodiscard]] static std::string VerifyStatus(std::string_view command, const VerifyResult& result);
    // The whole report: the status, the records removed per system, what was kept and why, and the project's nodes that now point at a missing file
    // (the first MaxListedNodes, the rest counted).
    [[nodiscard]] static std::string Verify(std::string_view command, const VerifyResult& result, const std::vector<MissingNode>& dangling);

    // 1234567 -> "1,234,567".
    [[nodiscard]] static std::string Count(std::size_t value);
};

} // namespace RetroManager
