// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "Data/Games/RetroGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Scraper/Media/AlternativeCounts.h"
#include "Scraper/ScreenScraper/ScreenScraperSystemMap.h"
#include "Support/TestScrapeFixture.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

constexpr int GameCount = 5000;

struct CostSlot
{
    GameImageMediaType type;
    const char* ssType;
};

constexpr CostSlot Slots[] = {{GameImageMediaType::BoxFront, "box-2D"},    {GameImageMediaType::ClearLogo, "wheel"},
                              {GameImageMediaType::Screenshot, "ss"},       {GameImageMediaType::Video, "video"},
                              {GameImageMediaType::Manual, "manuel"},       {GameImageMediaType::Marquee, "marquee"}};

} // namespace

// A measurement more than a test: the time of the alternatives check of one cell of the grid (the Media tab asks once per painted cell, on demand) on a made-up
// cache of 5,000 games x 6 slots (two cached pictures and three ScreenScraper medias of each type for every game, LaunchBox's made-up index). The numbers go to
// the output; only the answers are checked.
TEST_CASE("The alternatives check of a cell costs microseconds: a pass over 5,000 games x 6 slots")
{
    TestScrapeFixture fixture("AltCost");
    fixture.UseLaunchBox();
    const RetroSystemInfo* info = fixture.table.Find("snes");
    REQUIRE(info != nullptr);

    // The cache and the ScreenScraper shard of the made-up library.
    auto shard = fixture.shards->Shard("snes");
    REQUIRE(shard.has_value());
    std::vector<std::unique_ptr<RetroGame>> games;
    std::vector<std::unique_ptr<ScraperGameMedia>> nodes;
    for (int g = 0; g < GameCount; ++g)
    {
        const std::string name = "Made-up Game " + std::to_string(g);
        auto game = std::make_unique<RetroGame>();
        game->SetName(name);
        game->SetRomPath("./made-up-" + std::to_string(g) + ".sfc");
        games.push_back(std::move(game));
        ScreenScraperCacheGame entry;
        entry.gameName = CacheString(name);
        entry.gameId = CacheString(std::to_string(g + 1));
        entry.found = true;
        for (const CostSlot& slot : Slots)
        {
            for (int copy = 0; copy < 2; ++copy)
            {
                MediaRecord record;
                record.platform = info->cacheId;
                record.gameName = CacheString(name);
                record.SetMediaType(slot.type);
                record.SetSource(MediaSource::ScreenScraper);
                record.crc = CacheString(std::to_string(g) + "-" + slot.ssType + "-" + std::to_string(copy));
                record.storageLocation = CacheString("made-up/" + std::to_string(g) + "/" + slot.ssType + std::to_string(copy) + ".png");
                record.fileSize = 1000;
                fixture.media->AddRecord(record);
            }
            for (int copy = 0; copy < 3; ++copy)
            {
                ScreenScraperCacheMedia media;
                media.type = CacheString(slot.ssType);
                media.parent = CacheString("jeu");
                media.region = CacheString(copy == 0 ? "wor" : (copy == 1 ? "us" : "eu"));
                media.crc = CacheString(std::to_string(g) + "-" + slot.ssType + "-" + std::to_string(copy));
                media.format = CacheString("png");
                entry.medias.push_back(media);
            }
        }
        (*shard)->ReplaceEntry(std::move(entry));
    }
    // One node per slot, as a grid cell has: the picture it shows is the first cached copy.
    std::vector<ResolvedSlot> slots;
    for (const CostSlot& slot : Slots)
    {
        auto node = std::make_unique<ScraperGameMedia>();
        node->SetMediaType(slot.type);
        ResolvedSlot resolvedSlot;
        resolvedSlot.gameTypes = {slot.type};
        resolvedSlot.via = ResolvedSlot::Via::OwnNode;
        resolvedSlot.resolved = true;
        resolvedSlot.gameNode = node.get();
        resolvedSlot.storageLocation = "made-up/0/" + std::string(slot.ssType) + "0.png";
        slots.push_back(std::move(resolvedSlot));
        nodes.push_back(std::move(node));
    }

    AlternativeCounts counts(fixture.table, fixture.media.get(), fixture.shards.get(), fixture.launchBox.get());
    ResolvedSlots resolved;
    resolved.systemId = "snes";
    resolved.defaultSource = ImageSource::LaunchBoxFirst;
    std::size_t withAlternatives = 0;
    std::size_t cells = 0;
    const auto start = std::chrono::steady_clock::now();
    for (int g = 0; g < GameCount; ++g)
    {
        resolved.cacheName = games[static_cast<std::size_t>(g)]->Name();
        for (const ResolvedSlot& slot : slots)
        {
            if (counts.ForGameSlot(*games[static_cast<std::size_t>(g)], resolved, slot).any)
                ++withAlternatives;
            ++cells;
        }
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    // Every slot has a second cached picture and two more ScreenScraper medias besides the one shown (video and manual: the same, whatever the source setting).
    CHECK(cells == static_cast<std::size_t>(GameCount) * 6);
    CHECK(withAlternatives == cells);
    std::printf("RETRO_ALTERNATIVES_COST: %zu cells in %.3f s = %.1f us per cell\n", cells, seconds, seconds * 1e6 / static_cast<double>(cells));
    MESSAGE(cells << " cells in " << seconds << " s");
}
