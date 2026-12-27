#pragma once

#include <memory>
#include <optional>
#include <vector>

#include "Scraper/LaunchBox/LaunchBoxCandidate.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndex.h"
#include "Scraper/LaunchBox/LaunchBoxRequest.h"

namespace RetroManager
{

// Finds the LaunchBox images of a game: the old LaunchBoxMetadataIndex::Resolve and ResolveAll over a LaunchBoxImageIndex. The scrape job
// calls it. It holds nothing that changes, so any number of threads may call it at once.
//
// Which game: for an arcade system the ROM name is looked up first (Files.xml), then the normalised game name on each platform name of the
// system in order; the first that finds a game decides. Which image (Resolve): for each LaunchBox type of the wanted kind in order, for each
// region of the request's priority (the project's when the request has none; then North America, Europe, Japan and World when not in it) the
// LAST record of that type and region in the file; when no region matches, the last record of the type of any region; then the next type.
class LaunchBoxResolver
{
public:
    // `globalRegionPriority` is the order used for requests without their own.
    explicit LaunchBoxResolver(std::shared_ptr<const LaunchBoxImageIndex> index, std::vector<RegionEnum> globalRegionPriority = {});

    // The LaunchBox DatabaseID of the game, or 0.
    [[nodiscard]] std::int32_t FindDatabaseId(const LaunchBoxRequest& request) const;
    // The best image of the wanted kind, if the game has one (the old Resolve).
    [[nodiscard]] std::optional<LaunchBoxCandidate> Resolve(const LaunchBoxRequest& request) const;
    // Every image of the wanted kind, in the order of the file (the old ResolveAll): for a dimension search or an alternatives list.
    [[nodiscard]] std::vector<LaunchBoxCandidate> ResolveAll(const LaunchBoxRequest& request) const;
    // Every image of the wanted kind, best first: the one Resolve returns, then the one it would return if that one were absent, and so on.
    // For a download that failed.
    [[nodiscard]] std::vector<LaunchBoxCandidate> Ranked(const LaunchBoxRequest& request) const;

    [[nodiscard]] const LaunchBoxImageIndex& Index() const { return *m_index; }

private:
    [[nodiscard]] LaunchBoxCandidate MakeCandidate(std::int32_t databaseId, const LaunchBoxImageIndex::Image& image) const;
    [[nodiscard]] std::vector<RegionEnum> RegionOrder(const LaunchBoxRequest& request) const;
    // The type numbers of the wanted kind in the index, preferred first.
    [[nodiscard]] std::vector<int> WantedTypes(GameImageMediaType type) const;

    std::shared_ptr<const LaunchBoxImageIndex> m_index;
    std::vector<RegionEnum> m_globalRegionPriority;
};

} // namespace RetroManager
