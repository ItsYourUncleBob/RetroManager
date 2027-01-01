#include "Scraper/Scrape/ScrapeLogText.h"

#include <format>

#include "Browser/BrowserFormat.h"
#include "Scraper/Scrape/ScrapeProgressState.h"
#include "Scraper/Scrape/ScrapeProgressText.h"
#include "Scraper/Scrape/SlotConfigMatch.h"

namespace RetroManager
{

namespace
{

std::string AppliedLine(const ScrapeApplyReport& applied)
{
    if (!applied.changed)
        return "  applied: the project needed no change";
    std::string text = std::format("  applied: {} image(s) added to the project", applied.gameMediaCreated + applied.systemMediaCreated);
    if (applied.staleRemoved != 0)
        text += std::format(", {} stale entry(ies) replaced", applied.staleRemoved);
    if (applied.cleared != 0)
        text += std::format(", {} image(s) cleared", applied.cleared);
    if (applied.gameIdsLearned != 0)
        text += std::format(", {} ScreenScraper game id(s) learned", applied.gameIdsLearned);
    if (applied.gamesCreated != 0 || applied.systemsCreated != 0)
        text += std::format(", {} game(s) and {} system(s) added to the scraped tree", applied.gamesCreated, applied.systemsCreated);
    return text + " (one undo step)";
}

void AppendApplyNotes(std::string& text, const ScrapeApplyReport* applied)
{
    if (applied == nullptr)
        return;
    text += "\n" + AppliedLine(*applied);
    std::size_t shown = 0;
    for (const std::string& note : applied->notes)
    {
        if (++shown > ScrapeLogText::MaxLoggedNotes)
        {
            text += std::format("\n  skipped: ... and {} more", applied->notes.size() - ScrapeLogText::MaxLoggedNotes);
            break;
        }
        text += "\n  skipped: " + note;
    }
}

void AppendNotes(std::string& text, const std::vector<std::string>& notes)
{
    std::size_t shown = 0;
    for (const std::string& note : notes)
    {
        if (++shown > ScrapeLogText::MaxLoggedNotes)
        {
            text += std::format("\n  note: ... and {} more", notes.size() - ScrapeLogText::MaxLoggedNotes);
            break;
        }
        text += "\n  note: " + note;
    }
}

} // namespace

std::size_t ScrapeLogText::ImageCount(const ScrapeRunResult& run)
{
    std::size_t count = 0;
    for (const ScrapeSlotResult& slot : run.slots)
    {
        if (slot.outcome == ScrapeOutcome::Downloaded || slot.outcome == ScrapeOutcome::FromCache || slot.outcome == ScrapeOutcome::StaticFile ||
            slot.outcome == ScrapeOutcome::SystemImage || slot.outcome == ScrapeOutcome::Pixelcade)
            ++count;
    }
    return count;
}

std::string ScrapeLogText::Headline(std::string_view command, const ScrapeRunResult& run)
{
    const ScrapeCounts& c = run.counts;
    std::string text = std::format("{}: {} of {} image(s) done: {} downloaded ({}), {} from cache, {} not found, {} failed", command, c.slotsDone, c.slotsTotal,
                                   c.downloaded, BrowserFormat::Size(c.bytesDownloaded), c.fromCache + c.seeded, c.notFound, c.failed);
    text += "; " + ScrapeProgressText::ScreenScraperSummary(run.screenScraper);
    if (c.pixelcade != 0 || c.pixelcadeToReview != 0)
        text += std::format("; {} Pixelcade marquees matched, {} to review", c.pixelcade, c.pixelcadeToReview);
    if (c.cleared != 0)
        text += std::format("; {} cleared", c.cleared);
    if (c.kept != 0)
        text += std::format("; {} kept", c.kept);
    if (!run.notGames.empty())
        text += std::format("; {} marked as not a game", run.notGames.size());
    text += std::format("; {:.1f} s", run.seconds);
    if (run.cancelled)
        text += "; cancelled";
    return text;
}

std::string ScrapeLogText::PixelcadeReviewHint(const ScrapeRunResult& run)
{
    const std::size_t count = run.counts.pixelcadeToReview;
    if (count == 0)
        return {};
    return std::format("{} Pixelcade {} to review: Scrape > Review Pixelcade Matches...", count, count == 1 ? "marquee" : "marquees");
}

std::string ScrapeLogText::StatusLine(std::string_view command, const ScrapeRunResult& run)
{
    return Headline(command, run);
}

std::string ScrapeLogText::Scrape(std::string_view command, const ScrapeRunResult& run, const ScrapeApplyReport* applied, std::string_view reportFile)
{
    std::string text = Headline(command, run);
    // The failures first (what needs a look), capped.
    std::size_t failures = 0;
    for (const ScrapeSlotResult& slot : run.slots)
    {
        if (slot.outcome != ScrapeOutcome::Failed)
            continue;
        if (++failures > MaxLoggedFailures)
            continue;
        const std::string what = slot.isSystemSlot || slot.gameName.empty() ? "system images of " + slot.systemId : slot.gameName + " [" + slot.systemId + "]";
        text += std::format("\n  failed: {}, {}: {}", what, slot.slotName, slot.failure);
    }
    if (failures > MaxLoggedFailures)
        text += std::format("\n  failed: ... and {} more (the report lists them)", failures - MaxLoggedFailures);
    // The images that no longer fitted the configuration: replaced, cleared (the allowed sources have no image), or kept (the user pinned one, or a
    // source could not be asked).
    std::size_t listed = 0;
    for (const ScrapeSlotResult& slot : run.slots)
    {
        if (slot.mismatchReason.empty())
            continue;
        const std::string what = slot.gameName.empty() ? "system images of " + slot.systemId : slot.gameName + " [" + slot.systemId + "]";
        if (slot.hasRecord)
        {
            if (++listed > MaxLoggedFailures)
                continue;
            text += std::format("\n  replaced: {}, {}: replaced, {}, now {}", what, slot.slotName, slot.mismatchReason, SlotConfigMatch::SourceName(slot.record.Source()));
        }
        else if (slot.outcome == ScrapeOutcome::Cleared)
        {
            if (++listed > MaxLoggedFailures)
                continue;
            text += std::format("\n  cleared: {}, {}: cleared, {}", what, slot.slotName, slot.failure);
        }
        else if (slot.keptOldImage && slot.outcome == ScrapeOutcome::Kept)
        {
            if (++listed > MaxLoggedFailures)
                continue;
            text += std::format("\n  kept: {}, {}: kept, {}: {}", what, slot.slotName, slot.mismatchReason, slot.failure);
        }
    }
    if (listed > MaxLoggedFailures)
        text += std::format("\n  ... and {} more image(s) that no longer matched (the report lists them)", listed - MaxLoggedFailures);
    // The questionable Pixelcade matches (not applied), capped.
    std::size_t reviews = 0;
    for (const PixelcadeReviewEntry& entry : run.pixelcadeReview)
    {
        if (++reviews > MaxLoggedFailures)
            continue;
        text += std::format("\n  review: {} [{}], {}: {} (score {:.2f})", entry.gameName, entry.systemId, entry.slotName, entry.fileName, entry.score);
    }
    if (reviews > MaxLoggedFailures)
        text += std::format("\n  review: ... and {} more Pixelcade match(es) to review (the report lists them)", reviews - MaxLoggedFailures);
    AppendNotes(text, run.notes);
    AppendApplyNotes(text, applied);
    if (!reportFile.empty())
        text += std::format("\n  report: {}", reportFile);
    return text;
}

std::string ScrapeLogText::FillStatusLine(std::string_view command, const ScreenScraperCacheFillResult& fill)
{
    const ScreenScraperCacheFillCounts& c = fill.counts;
    std::string text = std::format("{}: {} game(s) asked about: {} found, {} not found, {} failed; {} already known", command, c.done, c.found, c.notFound, c.failed,
                                   c.alreadyKnown);
    if (fill.screenScraper.enabled || !fill.screenScraper.disabledReason.empty())
        text += "; " + ScrapeProgressText::ScreenScraperSummary(fill.screenScraper);
    else if (c.dailyRemaining >= 0)
        text += std::format("; {} requests left today", c.dailyRemaining);
    if (!fill.notGames.empty())
        text += std::format("; {} marked as not a game", fill.notGames.size());
    if (fill.stoppedEarly)
        text += "; stopped: " + fill.stopReason;
    if (fill.cancelled)
        text += "; cancelled";
    return text;
}

std::string ScrapeLogText::Fill(std::string_view command, const ScreenScraperCacheFillResult& fill, const ScrapeApplyReport* applied,
                                std::string_view reportFile)
{
    std::string text = FillStatusLine(command, fill) + std::format("; {:.1f} s", fill.seconds);
    if (fill.counts.failed != 0)
        text += std::format("\n  failed: {} game(s) could not be asked about now; running the command again asks about them", fill.counts.failed);
    AppendNotes(text, fill.notes);
    AppendApplyNotes(text, applied);
    if (!reportFile.empty())
        text += std::format("\n  report: {}", reportFile);
    return text;
}

} // namespace RetroManager