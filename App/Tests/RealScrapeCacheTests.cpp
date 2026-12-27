// An optional check of a real scrape cache. It runs only when the environment variable RETRO_REAL_SCRAPE_CACHE names a cache root, and then
// reads every file (MediaCache.dat and ScreenScraperCache/*.dat), writes it again in memory and compares with the bytes on disk. Nothing is
// written into the cache. When RETRO_REAL_SCRAPE_ROUNDTRIP names a folder, the stores are also run through their real save path: each file is
// copied into that folder, loaded, saved (atomically) and the saved bytes are compared with the original. Without the variable the test returns
// at once and prints nothing. Counts and timings are printed, never names.

// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "Scraper/Cache/CacheFileIo.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Scraper/Cache/ScreenScraperShard.h"

using namespace RetroManager;

namespace fs = std::filesystem;

namespace
{

std::string EnvironmentValue(const char* name)
{
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, name) != 0 || value == nullptr)
        return {};
    std::string text(value);
    std::free(value);
    return text;
}

double Seconds(std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

} // namespace

TEST_CASE("A real scrape cache reads and writes back byte for byte (only with RETRO_REAL_SCRAPE_CACHE)")
{
    const std::string rootText = EnvironmentValue("RETRO_REAL_SCRAPE_CACHE");
    if (rootText.empty())
        return;
    const fs::path root = fs::path(rootText);
    REQUIRE(fs::is_directory(root));
    const std::string roundTripText = EnvironmentValue("RETRO_REAL_SCRAPE_ROUNDTRIP");

    std::size_t files = 0;
    std::size_t skippedOld = 0;
    std::size_t records = 0;
    std::size_t games = 0;

    const fs::path mediaFile = ScrapeCachePaths::MediaCacheFile(root);
    if (fs::exists(mediaFile))
    {
        const std::string bytes = CacheFileIo::ReadAll(mediaFile).value();
        MediaCacheStore store(root);
        auto start = std::chrono::steady_clock::now();
        REQUIRE(store.LoadFromBytes(bytes).has_value());
        const double loadSeconds = Seconds(start);
        start = std::chrono::steady_clock::now();
        const std::string rewritten = store.Serialize();
        const double serializeSeconds = Seconds(start);
        CHECK(rewritten == bytes);
        records = store.Size();
        ++files;
        std::printf("RETRO_REAL_SCRAPE_CACHE: MediaCache.dat %zu bytes, %zu records, parse %.3f s, serialize %.3f s, %s\n", bytes.size(),
                    store.Size(), loadSeconds, serializeSeconds, rewritten == bytes ? "identical" : "DIFFERENT");

        if (!roundTripText.empty())
        {
            const fs::path scratch = fs::path(roundTripText);
            fs::create_directories(scratch);
            // Copy of the file, then the real load and save path on the copy.
            std::error_code code;
            fs::copy_file(mediaFile, ScrapeCachePaths::MediaCacheFile(scratch), fs::copy_options::overwrite_existing, code);
            REQUIRE_FALSE(code);
            MediaCacheStore copy(scratch);
            start = std::chrono::steady_clock::now();
            REQUIRE(copy.Load().has_value());
            const double fileLoad = Seconds(start);
            start = std::chrono::steady_clock::now();
            REQUIRE(copy.Save().has_value());
            const double fileSave = Seconds(start);
            CHECK(CacheFileIo::ReadAll(ScrapeCachePaths::MediaCacheFile(scratch)).value() == bytes);
            std::printf("RETRO_REAL_SCRAPE_CACHE: MediaCache.dat real load %.3f s, real save %.3f s\n", fileLoad, fileSave);
        }
    }

    const ScreenScraperCacheStore listing(root);
    for (const std::string& id : listing.SystemIdsOnDisk())
    {
        const fs::path file = ScrapeCachePaths::ScreenScraperFile(root, id);
        const std::string bytes = CacheFileIo::ReadAll(file).value();
        ScreenScraperShard shard(file);
        REQUIRE_MESSAGE(shard.LoadFromBytes(bytes).has_value(), "shard " << id);
        ++files;
        if (shard.WasDiscarded())
        {
            ++skippedOld;
            continue;
        }
        games += shard.Size();
        CHECK_MESSAGE(shard.Serialize() == bytes, "shard " << id);
        if (!roundTripText.empty())
        {
            const fs::path scratch = fs::path(roundTripText);
            std::error_code code;
            fs::create_directories(ScrapeCachePaths::ScreenScraperFolder(scratch), code);
            fs::copy_file(file, ScrapeCachePaths::ScreenScraperFile(scratch, id), fs::copy_options::overwrite_existing, code);
            REQUIRE_FALSE(code);
            ScreenScraperCacheStore copy(scratch);
            auto loaded = copy.Shard(id);
            REQUIRE(loaded.has_value());
            REQUIRE((*loaded)->Save().has_value());
            CHECK_MESSAGE(CacheFileIo::ReadAll(ScrapeCachePaths::ScreenScraperFile(scratch, id)).value() == bytes, "shard " << id << " saved");
        }
    }
    std::printf("RETRO_REAL_SCRAPE_CACHE: %zu files, %zu media records, %zu ScreenScraper games, %zu old-version shards skipped\n", files, records,
                games, skippedOld);
}
