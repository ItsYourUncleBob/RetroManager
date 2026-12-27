// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "Scraper/Cache/CacheFileIo.h"
#include "Scraper/Cache/QtStreamWriter.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Scraper/Cache/ScreenScraperShard.h"
#include "Support/TestFolder.h"
#include "Support/TestScrapeCacheFiles.h"

using namespace RetroManager;
using RetroManagerTests::TestFolder;
using RetroManagerTests::TestScrapeCacheFiles;

namespace fs = std::filesystem;

namespace
{

std::string Bytes(const fs::path& path)
{
    return CacheFileIo::ReadAll(path).value();
}

void Put(const fs::path& path, const std::string& bytes)
{
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

ScreenScraperShard MadeUpShard(const fs::path& file)
{
    ScreenScraperShard shard(file);
    shard.ReplaceEntry(TestScrapeCacheFiles::ShardEntry("Example Quest", true, 5));
    shard.ReplaceEntry(TestScrapeCacheFiles::ShardEntry("Missing \xF0\x9F\x8E\xAE Game", false, 0));
    shard.ReplaceEntry(TestScrapeCacheFiles::ShardEntry("Sample Game", true, 2));
    return shard;
}

} // namespace

TEST_CASE("A ScreenScraper shard is saved and loaded with the same entries and bytes")
{
    TestFolder folder("ShardRoundTrip");
    const fs::path file = ScrapeCachePaths::ScreenScraperFile(folder.Path(), "snes");
    ScreenScraperShard shard = MadeUpShard(file);
    CHECK(shard.IsDirty());
    REQUIRE(shard.Save().has_value());
    CHECK_FALSE(shard.IsDirty());

    ScreenScraperShard loaded(file);
    REQUIRE(loaded.Load().has_value());
    CHECK(loaded.LoadedVersion() == 4);
    REQUIRE(loaded.Size() == 3);
    CHECK(loaded.Entries() == shard.Entries());
    CHECK(loaded.Serialize() == Bytes(file));
    const std::string bytes = Bytes(file);
    CHECK(bytes.substr(0, 8) == std::string("RSSC\0\0\0\4", 8));
}

TEST_CASE("Shard entries keep the order of the file; a replaced entry stays in place and a new one goes last")
{
    ScreenScraperShard shard(fs::path("D:/Example/cache/ScreenScraperCache/snes.dat"));
    shard.ReplaceEntry(TestScrapeCacheFiles::ShardEntry("B Game", true, 1));
    shard.ReplaceEntry(TestScrapeCacheFiles::ShardEntry("A Game", true, 1));
    shard.ReplaceEntry(TestScrapeCacheFiles::ShardEntry("C Game", true, 1));
    ScreenScraperGameEntry replacement = TestScrapeCacheFiles::ShardEntry("A Game", false, 0);
    shard.ReplaceEntry(replacement);
    shard.ReplaceEntry(TestScrapeCacheFiles::ShardEntry("D Game", true, 1));
    REQUIRE(shard.Size() == 4);
    CHECK(shard.Entries()[0].gameName.text == "B Game");
    CHECK(shard.Entries()[1].gameName.text == "A Game");
    CHECK_FALSE(shard.Entries()[1].found);
    CHECK(shard.Entries()[3].gameName.text == "D Game");
    CHECK(shard.Find("C Game") != nullptr);
    CHECK(shard.Find("c game") == nullptr);
    CHECK(shard.Find("Nothing") == nullptr);

    ScreenScraperShard loaded(fs::path("D:/Example/cache/ScreenScraperCache/snes.dat"));
    REQUIRE(loaded.LoadFromBytes(shard.Serialize()).has_value());
    CHECK(loaded.Entries() == shard.Entries());
}

TEST_CASE("Shard freshness counts calendar days")
{
    ScreenScraperShard shard(fs::path("D:/Example/cache/ScreenScraperCache/snes.dat"));
    ScreenScraperGameEntry entry = TestScrapeCacheFiles::ShardEntry("Example Quest", true, 0);
    entry.lastFetched.julianDay = 2461000;
    shard.ReplaceEntry(entry);
    ScreenScraperGameEntry never = TestScrapeCacheFiles::ShardEntry("Never", true, 0);
    never.lastFetched = QtDateTime();
    shard.ReplaceEntry(never);
    QtDateTime now;
    now.julianDay = 2461006;
    now.milliseconds = 0;
    CHECK(shard.IsFresh("Example Quest", 7, now));
    CHECK_FALSE(shard.IsFresh("Example Quest", 6, now));
    CHECK_FALSE(shard.IsFresh("Never", 7, now));
    CHECK_FALSE(shard.IsFresh("Absent", 7, now));
}

TEST_CASE("An older ScreenScraper shard is dropped as the old tool drops it; an unreadable one is an error and is not overwritten")
{
    TestFolder folder("ShardUnreadable");
    const fs::path file = ScrapeCachePaths::ScreenScraperFile(folder.Path(), "snes");
    const std::string good = MadeUpShard(file).Serialize();

    SUBCASE("version 3 is discarded (empty shard, can be saved over)")
    {
        std::string old = good;
        old[7] = 3;
        Put(file, old);
        ScreenScraperShard shard(file);
        REQUIRE(shard.Load().has_value());
        CHECK(shard.WasDiscarded());
        CHECK(shard.LoadedVersion() == 3);
        CHECK(shard.Size() == 0);
        shard.ReplaceEntry(TestScrapeCacheFiles::ShardEntry("Fresh", true, 1));
        CHECK(shard.Save().has_value());
        CHECK(Bytes(file) != old);
    }
    std::string content;
    SUBCASE("another magic")
    {
        content = good;
        content[1] = 'X';
    }
    SUBCASE("a newer version")
    {
        content = good;
        content[7] = 9;
    }
    SUBCASE("truncated")
    {
        content = good.substr(0, good.size() - 3);
    }
    SUBCASE("bytes after the last entry")
    {
        content = good + "x";
    }
    if (!content.empty())
    {
        Put(file, content);
        ScreenScraperShard shard(file);
        REQUIRE_FALSE(shard.Load().has_value());
        shard.ReplaceEntry(TestScrapeCacheFiles::ShardEntry("Fresh", true, 1));
        const std::expected<void, GenericData::Error> saved = shard.Save();
        REQUIRE_FALSE(saved.has_value());
        CHECK(saved.error().Message().find("Refusing to save") != std::string_view::npos);
        CHECK(Bytes(file) == content);
    }
}

TEST_CASE("A ScreenScraper shard cut at any byte is an error")
{
    const std::string good = MadeUpShard(fs::path("D:/Example/cache/ScreenScraperCache/snes.dat")).Serialize();
    for (std::size_t length = 0; length < good.size(); ++length)
    {
        ScreenScraperShard shard(fs::path("D:/Example/cache/ScreenScraperCache/snes.dat"));
        REQUIRE_MESSAGE(!shard.LoadFromBytes(std::string_view(good).substr(0, length)).has_value(), "length " << length);
    }
}

TEST_CASE("A ScreenScraper shard with absurd counts is an error")
{
    QtStreamWriter writer;
    writer.WriteU32(ScreenScraperShard::Magic);
    writer.WriteU32(4);
    writer.WriteU32(0x7FFFFFFFu);
    ScreenScraperShard shard(fs::path("D:/Example/cache/ScreenScraperCache/snes.dat"));
    CHECK_FALSE(shard.LoadFromBytes(writer.Bytes()).has_value());
}

TEST_CASE("The store loads each system's shard on first use and saves the changed ones")
{
    TestFolder folder("ShardStore");
    {
        ScreenScraperCacheStore store(folder.Path());
        CHECK(store.SystemIdsOnDisk().empty());
        auto snes = store.Shard("snes");
        REQUIRE(snes.has_value());
        CHECK((*snes)->Size() == 0);
        (*snes)->ReplaceEntry(TestScrapeCacheFiles::ShardEntry("Example Quest", true, 3));
        auto nes = store.Shard("nes");
        REQUIRE(nes.has_value());
        CHECK(*store.Shard("snes") == *snes); // the same object
        CHECK(store.IsAnyDirty());
        REQUIRE(store.SaveDirtyShards().has_value());
        CHECK_FALSE(store.IsAnyDirty());
        CHECK(store.SystemIdsOnDisk() == std::vector<std::string>{"snes"}); // nes was never changed: no file
    }
    ScreenScraperCacheStore again(folder.Path());
    auto snes = again.Shard("snes");
    REQUIRE(snes.has_value());
    CHECK((*snes)->Size() == 1);

    // A broken file: the shard of that system reports the error every time and saves nothing.
    Put(ScrapeCachePaths::ScreenScraperFile(folder.Path(), "gba"), "junk");
    CHECK_FALSE(again.Shard("gba").has_value());
    CHECK_FALSE(again.Shard("gba").has_value());
    CHECK(Bytes(ScrapeCachePaths::ScreenScraperFile(folder.Path(), "gba")) == "junk");
}
