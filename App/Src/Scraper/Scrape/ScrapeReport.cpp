#include "Scraper/Scrape/ScrapeReport.h"

#include <algorithm>
#include <format>
#include <map>
#include <vector>

#include "FileUtil.h"
#include "Scraper/Cache/CacheEnumNames.h"
#include "Scraper/Scrape/ScrapeProgressText.h"
#include "Scraper/Scrape/SlotConfigMatch.h"

namespace RetroManager
{

namespace
{

std::string Pad(const std::string& text, std::size_t width)
{
    return text.size() >= width ? text : text + std::string(width - text.size(), ' ');
}

struct TypeTally
{
    int launchBox = 0;
    int screenScraper = 0;
    int pixelcade = 0;
    int cached = 0;
    int missing = 0;
    int failed = 0;
};

bool IsWork(const ScrapeSlotResult& result)
{
    return !result.mismatchReason.empty() || result.outcome == ScrapeOutcome::Kept || result.outcome == ScrapeOutcome::Cleared || result.outcome == ScrapeOutcome::Downloaded || result.outcome == ScrapeOutcome::Pixelcade || result.outcome == ScrapeOutcome::NotFound || result.outcome == ScrapeOutcome::Failed ||
           result.outcome == ScrapeOutcome::SystemImage || (result.outcome == ScrapeOutcome::Skipped && result.failure != "cancelled");
}

// The section that names the games; nothing when there are none.
std::string NotGameSection(const std::vector<ScrapeNotGame>& notGames)
{
    if (notGames.empty())
        return {};
    std::string out = "=== MARKED AS NOT A GAME ===\n\n";
    out += "(ScreenScraper marks these as not a game. Nothing was changed or switched off because of it.)\n\n";
    for (const ScrapeNotGame& game : notGames)
        out += std::format("  {} [{}]\n", game.gameName, game.systemId);
    out += "\n";
    return out;
}

} // namespace

std::string ScrapeReport::FillText(const ScreenScraperCacheFillResult& fill, std::string_view projectName, std::string_view generated)
{
    const ScreenScraperCacheFillCounts& c = fill.counts;
    std::string out = "RetroManager ScreenScraper Cache Report\n";
    out += std::format("Generated: {}\n", generated);
    out += std::format("Project: {}\n\n", projectName);
    out += "=== SUMMARY ===\n";
    out += std::format("Games in scope: {}\n", c.gamesInScope);
    out += std::format("Already known: {}\n", c.alreadyKnown);
    out += std::format("Asked about: {} ({} found, {} not found, {} failed){}\n", c.done, c.found, c.notFound, c.failed,
                       fill.cancelled ? " (the run was cancelled)" : "");
    if (!fill.notGames.empty())
        out += std::format("Marked as not a game: {}\n", fill.notGames.size());
    if (fill.stoppedEarly)
        out += std::format("Stopped: {}\n", fill.stopReason);
    out += ScrapeProgressText::ScreenScraperSummary(fill.screenScraper) + "\n\n";
    if (!fill.notes.empty())
    {
        out += "=== NOTES ===\n";
        for (const std::string& note : fill.notes)
            out += "  " + note + "\n";
        out += "\n";
    }
    out += NotGameSection(fill.notGames);
    return out;
}

std::string ScrapeReport::Text(const ScrapeRunResult& run, std::string_view projectName, std::string_view generated)
{
    const ScrapeCounts& c = run.counts;
    std::string out;
    out += "RetroManager Scrape Report\n";
    out += std::format("Generated: {}\n", generated);
    out += std::format("Project: {}\n\n", projectName);

    out += "=== SUMMARY ===\n";
    out += std::format("Slots requested: {}\n", c.slotsTotal);
    out += std::format("Slots done: {}{}\n", c.slotsDone, run.cancelled ? " (the run was cancelled)" : "");
    out += std::format("Downloaded: {} ({} from LaunchBox, {} from ScreenScraper, {} bytes of pictures)\n", c.downloaded, c.launchBoxDownloads,
                       c.screenScraperDownloads, c.bytesDownloaded);
    if (c.videosDownloaded != 0 || c.manualsDownloaded != 0 || c.filesOverLimit != 0)
        out += std::format("Videos and manuals: {} video(s) ({} bytes), {} manual(s) ({} bytes), {} skipped as larger than the limit of the scraper configuration\n",
                           c.videosDownloaded, c.videoBytes, c.manualsDownloaded, c.manualBytes, c.filesOverLimit);
    out += std::format("Cache hits (no download needed): {} (already known: {}, file of this game: {})\n", c.fromCache + c.seeded, c.fromCache, c.seeded);
    out += std::format("Static files: {}\n", c.staticFile);
    if (c.pixelcade != 0 || c.pixelcadeToReview != 0)
        out += std::format("Pixelcade marquees: {} matched, {} to review (matched: used where they are, nothing was copied; to review: not applied, see below)\n",
                           c.pixelcade, c.pixelcadeToReview);
    std::size_t replaced = 0;
    for (const ScrapeSlotResult& result : run.slots)
        if (!result.mismatchReason.empty() && result.hasRecord)
            ++replaced;
    if (replaced != 0 || c.cleared != 0 || c.kept != 0)
        out += std::format("Images that no longer matched the configuration: {} replaced, {} cleared, {} kept ({})\n", replaced, c.cleared, c.kept,
                           "cleared: the allowed sources have no image; kept: a record is pinned for the slot, or a source could not be asked");
    out += std::format("Satisfied by the system's own image: {}\n", c.systemMedia);
    out += std::format("Not found on any configured source: {}\n", c.notFound);
    out += std::format("Failed: {}\n", c.failed);
    out += std::format("Skipped: {}\n", c.skipped);
    if (!run.notGames.empty())
        out += std::format("Marked as not a game: {}\n", run.notGames.size());
    out += std::format("HTTP requests: {} (ScreenScraper game queries: {}, system lists: {}, image peeks: {})\n", c.httpRequests,
                       c.screenScraperGameInfoRequests, c.screenScraperSystemListRequests, c.peeks);
    out += std::format("New cache records: {}, files written: {}, stale records removed: {}\n", c.newRecords, c.filesWritten, c.staleRecordsRemoved);
    out += std::format("Time: {:.1f} s\n", run.seconds);
    out += ScrapeProgressText::ScreenScraperSummary(run.screenScraper) + "\n";
    out += "(\"Not found\" means every configured source answered and none has the image; \"Failed\" means an error stopped the search.)\n\n";

    if (!run.notes.empty())
    {
        out += "=== NOTES ===\n";
        for (const std::string& note : run.notes)
            out += "  " + note + "\n";
        out += "\n";
    }

    out += NotGameSection(run.notGames);

    std::map<std::string, TypeTally> tally;
    for (const ScrapeSlotResult& result : run.slots)
    {
        if (result.isSystemSlot && result.typeName.empty() && !result.hasRecord)
            continue;
        const std::string type = result.hasRecord && result.outcome != ScrapeOutcome::StaticFile
                                     ? (result.record.isSystemMedia ? CacheEnumNames::SystemMediaType(result.record.systemMediaType)
                                                                    : CacheEnumNames::GameMediaType(result.record.mediaType))
                                     : result.typeName;
        TypeTally& t = tally[type.empty() ? "?" : type];
        switch (result.outcome)
        {
        case ScrapeOutcome::Downloaded:
        case ScrapeOutcome::SystemImage:
            (result.record.Source() == MediaSource::LaunchBox ? t.launchBox : t.screenScraper)++;
            break;
        case ScrapeOutcome::FromCache:
        case ScrapeOutcome::Seeded:
            ++t.cached;
            break;
        case ScrapeOutcome::NotFound: ++t.missing; break;
        case ScrapeOutcome::Failed: ++t.failed; break;
        case ScrapeOutcome::Pixelcade: ++t.pixelcade; break;
        default: break;
        }
    }
    out += "By media type:\n";
    for (const auto& [type, t] : tally)
        out += std::format("  {} LB={} SS={}{} cached={} missing={} failed={}\n", Pad(type, 20), t.launchBox, t.screenScraper,
                           t.pixelcade != 0 ? std::format(" PC={}", t.pixelcade) : std::string(), t.cached, t.missing, t.failed);

    out += "\n=== DETAIL (by game) ===\n\n";
    out += "(Games whose slots were all satisfied without a download, and found everything, are omitted; see \"Cache hits\" above.)\n\n";
    std::vector<std::string> order;
    std::map<std::string, std::vector<const ScrapeSlotResult*>> byGame;
    for (const ScrapeSlotResult& result : run.slots)
    {
        const std::string key = result.systemId + "\n" + (result.isSystemSlot ? std::string("(system)") : result.gameName);
        if (!byGame.contains(key))
            order.push_back(key);
        byGame[key].push_back(&result);
    }
    for (const std::string& key : order)
    {
        const std::vector<const ScrapeSlotResult*>& results = byGame[key];
        if (std::none_of(results.begin(), results.end(), [](const ScrapeSlotResult* r) { return IsWork(*r); }))
            continue;
        const ScrapeSlotResult& first = *results.front();
        out += std::format("{} [{}]\n", first.isSystemSlot ? std::string("(system images)") : first.gameName, first.systemId);
        for (const ScrapeSlotResult* result : results)
        {
            if (!IsWork(*result))
                continue;
            const std::string type = result->typeName.empty() && result->hasRecord ? CacheEnumNames::GameMediaType(result->record.mediaType) : result->typeName;
            if (!result->mismatchReason.empty() && result->hasRecord)
            {
                out += std::format("  {}: replaced, {}, now {} -> {}\n", Pad(result->slotName.empty() ? type : result->slotName, 16), result->mismatchReason,
                                   SlotConfigMatch::SourceName(result->record.Source()), result->record.storageLocation.text);
                continue;
            }
            if (result->outcome == ScrapeOutcome::Cleared)
            {
                out += std::format("  {}: cleared, {}\n", Pad(result->slotName.empty() ? type : result->slotName, 16), result->failure);
                continue;
            }
            if (result->outcome == ScrapeOutcome::Kept)
            {
                out += std::format("  {}: kept: {}\n", Pad(result->slotName.empty() ? type : result->slotName, 16), result->failure);
                continue;
            }
            switch (result->outcome)
            {
            case ScrapeOutcome::Downloaded:
            case ScrapeOutcome::SystemImage:
            {
                const std::string source = result->record.Source() == MediaSource::LaunchBox ? "LaunchBox" : "ScreenScraper";
                out += std::format("  {}: {} -> {}{}\n", Pad(type, 16), Pad(source, 14), result->record.storageLocation.text,
                                   result->level > 0 ? std::format(" (fallback level {})", result->level) : std::string());
                break;
            }
            case ScrapeOutcome::Pixelcade:
                out += std::format("  {}: {} -> {}{}\n", Pad(type, 16), Pad("Pixelcade", 14), result->record.storageLocation.text,
                                   result->level > 0 ? std::format(" (fallback level {})", result->level) : std::string());
                break;
            case ScrapeOutcome::NotFound:
                out += std::format("  {}: not found on any configured source\n", Pad(type, 16));
                break;
            case ScrapeOutcome::Failed:
                out += std::format("  {}: FAILED: {}\n", Pad(type, 16), result->failure);
                break;
            default:
                out += std::format("  {}: skipped: {}\n", Pad(type, 16), result->failure);
                break;
            }
        }
    }
    if (!run.pixelcadeReview.empty())
    {
        out += "\n=== PIXELCADE MATCHES TO REVIEW ===\n\n";
        out += "(Questionable matches, score 0.5 up to 0.85: not applied. Use Review Pixelcade Matches to accept the ones that are right.)\n\n";
        for (const PixelcadeReviewEntry& entry : run.pixelcadeReview)
            out += std::format("{} [{}]\n  {}: {} (score {:.2f})\n", entry.gameName, entry.systemId, Pad(entry.slotName, 16), entry.fileName, entry.score);
    }
    return out;
}

std::expected<std::filesystem::path, GenericData::Error> ScrapeReport::Write(const std::filesystem::path& projectFolder, std::string_view text)
{
    if (projectFolder.empty())
        return std::unexpected(GenericData::Error("The project has no folder to write the scrape report to"));
    const std::filesystem::path file = projectFolder / std::string(FileName);
    if (auto written = GenericData::FileUtil::WriteTextFileAtomic(file, std::string(text)); !written)
        return std::unexpected(written.error());
    return file;
}

} // namespace RetroManager
