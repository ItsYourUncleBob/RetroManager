#pragma once

#include <expected>

#include "Error.h"
#include "GDDocument.h"
#include "Scraper/Scrape/ScrapeCacheNames.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Reads the project and says which images a scrape has to fill (main thread, nothing is changed; plan 7.2).
//
// Which games: Project and System take the games that are effectively included (D24: scraping serves a build), Games takes exactly the games
// it is given. Which slots: every ScraperGameMediaConfig of every ScraperSystemConfig that covers the system (SpecificSystems empty covers
// all), and the MixGameMediaSources of the mixes those configurations publish (the layer's own embedded source, else the one it refers to;
// every MixImageFallback level counts). System images: the ScraperSystemMediaConfigs of the configurations and the MixSystemMediaSources
// of their mixes, one per media type.
//
// `cacheNames` (optional) is what the cache already holds: a game without a CacheName gets the name the cache knows it by (ScrapeCacheNames::Choose);
// without it the game's own name is used.
//
// A slot is left out when its own ScraperGameMedia (ConfigRef = the slot) has a file on disk that still fits the slot's configuration
// (SlotConfigMatch), uses a file of the user's (an absolute location; a Pixelcade marquee is not one: it is judged by SlotConfigMatch and scraped again when its file is gone), or is Locked (never touched). A node with a file that no longer fits is in the
// snapshot with `mismatchReason` (kept by the slot processor when nothing better is found, or when a record is pinned for it). A node whose
// file is gone does not count: the slot is in the snapshot with that node as `staleNodeId`. A node that refers to a file outside the cache
// that is missing is a user's reference: it is never replaced, and is noted. Every game of a result is stored under its CacheName.
class ScrapeSnapshotBuilder
{
public:
    ScrapeSnapshotBuilder() = delete;

    // What the snapshot is for.
    enum class Purpose
    {
        // The images of the slots (the normal scrape).
        Scrape,
        // Only the games (no slots): the ScreenScraper cache fill asks about every game in scope, whatever its images.
        CacheFill,
        // Re-evaluate Best Matches: only the slots that have their own unlocked node with a file and either use a dimension search or are filled by
        // a fallback (the node is the slot's staleNodeId, so that the applier replaces it when a different image wins).
        Reevaluate,
        // The alternatives of ONE slot (request.slotId): Games scope with one game for a game slot, SystemImages scope with a system id for a
        // system slot. The slot is in the snapshot whatever its node, its file or its lock say.
        Alternatives
    };

    // An Error when the project has no scraper or games container, or a game or system of the request is not in the project.
    [[nodiscard]] static std::expected<ScrapeSnapshot, GenericData::Error> Build(const GenericData::GDDocument& document,
                                                                                 const ScrapeScopeRequest& request, const RetroSystemTable& table,
                                                                                 Purpose purpose = Purpose::Scrape,
                                                                                 const ScrapeCacheNames* cacheNames = nullptr);
};

} // namespace RetroManager
