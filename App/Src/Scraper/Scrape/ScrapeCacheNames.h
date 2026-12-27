#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// The game names the scrape cache already holds, per system (the media records of the platform and the entries of the system's ScreenScraper
// shard), so that a game that is scraped for the first time is stored under the name the old cache knows it by. The old tool's names carry no
// region or revision tags ("Some Game"), while the names in a project do ("Some Game (USA)"). Read-only: built from loaded stores, never
// changes them.
//
// Choose() is the rule for the CacheName of a game that has none yet:
//  1. a name the cache holds exactly as the game is called now;
//  2. else a cache name of the same system that is the same title once bracketed groups are removed and case, accents and punctuation are
//     ignored (TitleText). One match: that name. Several: the one equal, ignoring case, to the game's name without its bracketed groups;
//     then the one with the most media records; then the first alphabetically;
//  3. else the game's own name.
// An empty key never matches. Arcade systems keep exact matching only: their cache names are descriptions whose brackets are part of the
// title ("1942 (Revision B)").
class ScrapeCacheNames
{
public:
    // From loaded stores. `shards` is asked for every system of the table (a missing file is an empty shard; an unreadable one adds nothing).
    [[nodiscard]] static ScrapeCacheNames Build(const RetroSystemTable& table, const MediaCacheStore& media, ScreenScraperCacheStore& shards);

    // Adds a name with the number of media records under it (0: only a ScreenScraper shard entry). For Build and for tests.
    void Add(std::string_view systemId, std::string_view name, std::size_t mediaRecords);

    [[nodiscard]] std::string Choose(std::string_view systemId, std::string_view gameName, bool isArcade) const;

    // True when the cache holds this exact name for the system.
    [[nodiscard]] bool Has(std::string_view systemId, std::string_view name) const;

    // The key two names must share to be the same title (empty: matches nothing).
    [[nodiscard]] static std::string KeyOf(std::string_view name);

    [[nodiscard]] std::size_t NameCount() const;
    [[nodiscard]] bool IsEmpty() const { return m_systems.empty(); }

private:
    struct SystemNames
    {
        // name -> media records
        std::unordered_map<std::string, std::size_t> exact;
        // key -> names with that key
        std::unordered_map<std::string, std::vector<std::string>> byKey;
    };
    std::unordered_map<std::string, SystemNames> m_systems;
};

} // namespace RetroManager
