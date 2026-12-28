#pragma once

#include <expected>
#include <string>
#include <vector>

#include "Error.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Scrape/ScrapeResult.h"

namespace RetroManager
{

// What applying the results changed.
struct ScrapeApplyReport
{
    std::size_t systemsCreated = 0;
    std::size_t gamesCreated = 0;
    std::size_t gameMediaCreated = 0;
    std::size_t systemMediaCreated = 0;
    std::size_t staleRemoved = 0;
    // Nodes removed because the configuration no longer allows their image and the allowed sources have none (not counted in staleRemoved).
    std::size_t cleared = 0;
    std::size_t cacheNamesFixed = 0;
    std::size_t gameIdsLearned = 0;
    std::size_t hasAlternativesChanged = 0;
    // Results left out and why (a node the user locked, a game that is no longer in the project, ...).
    std::vector<std::string> notes;

    // True when the project was changed at all (an undo step exists).
    bool changed = false;
};

// Puts the results of a run into the project (main thread), as ONE undo step (plan 7.6): ScraperSystem and ScraperGame nodes are created
// where they are missing, a game's CacheName is fixed on its first scrape, each slot that was filled gets its own ScraperGameMedia (named
// after the media type, ConfigRef = the slot, the fields of the cache record), a node whose file was gone is replaced, a learned
// ScreenScraper game id is stored when the game has none, ScraperSystemMedia is created for the system's own images, and HasAlternatives is set
// from the number of cached versions. A node that is Locked is never touched; a node that exists and is not stale is left as it is.
class ScrapeResultApplier
{
public:
    ScrapeResultApplier() = delete;

    // `cache` is read (the counts of versions); it must not be changed by another thread meanwhile (the run is over). Nothing is changed, and
    // no undo step made, when there is nothing to apply.
    [[nodiscard]] static std::expected<ScrapeApplyReport, GenericData::Error> Apply(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                                   const ScrapeRunResult& run, const MediaCacheStore& cache,
                                                                                   std::string undoText = "Scrape");
};

} // namespace RetroManager
