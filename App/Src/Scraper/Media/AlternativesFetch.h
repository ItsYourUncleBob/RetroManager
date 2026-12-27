#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <vector>

#include "Error.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Scrape/ScrapeResult.h"
#include "Scraper/Scrape/ScrapeResultApplier.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"
#include "Systems/RetroSystemTable.h"
#include "UniqueId.h"

namespace RetroManager
{

class RetroGame;
class RetroSystem;

// What a fetch of alternatives came to, for the dialog.
struct AlternativesFetchResult
{
    // The records the run added to the cache, as they arrived.
    std::vector<MediaRecord> added;
    ScrapeCounts counts;
    bool cancelled = false;
    std::vector<std::string> notes;
    // Whether the slot has more than one picture in the cache now (by the AlternativesCollector's rules): what the caller sets HasAlternatives
    // from (the run itself changes nothing in the project).
    bool hasAlternatives = false;
    std::size_t picturesInCache = 0;
};

// The two sides of "Fetch Alternatives" and of "Re-evaluate Best Matches" that are not the engine: making the snapshot (main thread, reads the
// document) and using the result (main thread). The run in between is ScrapeEngine::RunAlternatives / RunReevaluate on a worker (ScrapeRunTask
// with the matching Kind); it never changes the project.
class AlternativesFetch
{
public:
    AlternativesFetch() = delete;

    // Main thread. One game slot (all the types of its chain) / one system slot. An Error when the slot does not apply.
    [[nodiscard]] static std::expected<ScrapeSnapshot, GenericData::Error> MakeSnapshot(const GenericData::GDDocument& document, const RetroSystemTable& table,
                                                                                       const RetroGame& game, const GenericData::UniqueId& slotId,
                                                                                       const std::filesystem::path& romFolder = {});
    [[nodiscard]] static std::expected<ScrapeSnapshot, GenericData::Error> MakeSnapshotForSystem(const GenericData::GDDocument& document,
                                                                                                const RetroSystemTable& table, const RetroSystem& system,
                                                                                                const GenericData::UniqueId& slotId);
    // Main thread, after the run, with the cache the run saved (a store loaded now). Does not change the project.
    [[nodiscard]] static AlternativesFetchResult Summarize(const GenericData::GDDocument& document, const RetroSystemTable& table, const ScrapeRunResult& run,
                                                           const MediaCacheStore& cache, const RetroGame* game, const RetroSystem* system,
                                                           const GenericData::UniqueId& slotId);
};

// Re-evaluate Best Matches (main thread parts).
class ReevaluateBestMatches
{
public:
    ReevaluateBestMatches() = delete;

    // Scope: project, a system, or games (request.scope and its ids). The snapshot holds only the slots that can change.
    [[nodiscard]] static std::expected<ScrapeSnapshot, GenericData::Error> MakeSnapshot(const GenericData::GDDocument& document, const RetroSystemTable& table,
                                                                                       const ScrapeScopeRequest& request);
    // The result as ONE undo step ("Re-evaluate Best Matches") through the existing applier; slots that stay as they are cost no command. Nothing
    // is pushed when nothing changes.
    [[nodiscard]] static std::expected<ScrapeApplyReport, GenericData::Error> Apply(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                                   const ScrapeRunResult& run, const MediaCacheStore& cache);
};

} // namespace RetroManager
