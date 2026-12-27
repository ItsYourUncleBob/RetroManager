// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "Scraper/Cache/CacheDumpCommand.h"
#include "Scraper/Cache/CacheFileIo.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Cache/ScreenScraperShard.h"
#include "Support/TestFolder.h"
#include "Support/TestScrapeCacheFiles.h"

using namespace RetroManager;
using RetroManagerTests::TestFolder;
using RetroManagerTests::TestScrapeCacheFiles;

namespace fs = std::filesystem;

namespace
{

struct Result
{
    int code = -1;
    std::string out;
    std::string err;
};

Result Dump(std::vector<std::string> arguments, const RetroSystemTable* table)
{
    std::ostringstream out;
    std::ostringstream err;
    Result result;
    result.code = CacheDumpCommand::Run(arguments, table, out, err);
    result.out = out.str();
    result.err = err.str();
    return result;
}

void Put(const fs::path& path, const std::string& bytes)
{
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

// A made-up cache: six media records (snes, nes, an unknown platform) and the shards of snes and nes.
void BuildCache(const fs::path& root)
{
    MediaCacheStore media(root);
    for (const MediaRecord& record : TestScrapeCacheFiles::MixedRecords())
        media.AddRecord(record);
    REQUIRE(media.Save().has_value());
    ScreenScraperShard snes(ScrapeCachePaths::ScreenScraperFile(root, "snes"));
    snes.ReplaceEntry(TestScrapeCacheFiles::ShardEntry("Example Quest", true, 4));
    snes.ReplaceEntry(TestScrapeCacheFiles::ShardEntry("Missing Game", false, 0));
    REQUIRE(snes.Save().has_value());
    ScreenScraperShard nes(ScrapeCachePaths::ScreenScraperFile(root, "nes"));
    nes.ReplaceEntry(TestScrapeCacheFiles::ShardEntry("Sample Game", true, 1));
    REQUIRE(nes.Save().has_value());
}

std::vector<std::string> Lines(const std::string& text)
{
    std::vector<std::string> lines;
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line))
        lines.push_back(line);
    return lines;
}

std::vector<std::string> Fields(const std::string& line)
{
    std::vector<std::string> fields;
    std::size_t start = 0;
    for (;;)
    {
        const std::size_t tab = line.find('\t', start);
        if (tab == std::string::npos)
        {
            fields.push_back(line.substr(start));
            return fields;
        }
        fields.push_back(line.substr(start, tab - start));
        start = tab + 1;
    }
}

} // namespace

TEST_CASE("CacheDump summary lists every file with its counts")
{
    TestFolder folder("DumpSummary");
    BuildCache(folder.Path());
    const auto table = RetroSystemTable::Load(fs::path(RETRO_ASSETS_DIR) / "Data" / "Systems.json");
    REQUIRE(table.has_value());

    for (const std::vector<std::string>& arguments :
         {std::vector<std::string>{folder.Path().string()}, std::vector<std::string>{folder.Path().string(), "summary"}})
    {
        const Result result = Dump(arguments, &*table);
        CHECK(result.code == 0);
        CHECK(result.out.find("MediaCache.dat  magic RMCX  version 4") != std::string::npos);
        CHECK(result.out.find("records 6") != std::string::npos);
        CHECK(result.out.find("peeked-only 1, system media 2, absolute storage location 1, preferred 2") != std::string::npos);
        CHECK(result.out.find("by platform: #9999 1, nes 1, snes 4") != std::string::npos);
        CHECK(result.out.find("BoxFront 1") != std::string::npos);
        CHECK(result.out.find("#777 1") != std::string::npos); // the unknown media type
        CHECK(result.out.find("by source: #55 1, LaunchBox 1, Local 1, ScreenScraper 3") != std::string::npos);
        CHECK(result.out.find("ScreenScraperCache/nes.dat  magic RSSC  version 4") != std::string::npos);
        CHECK(result.out.find("games 2  found 1  not found 1  media entries 4") != std::string::npos);
    }
}

TEST_CASE("CacheDump summary of an empty cache and of a missing folder")
{
    TestFolder folder("DumpEmpty");
    const Result empty = Dump({folder.Path().string()}, nullptr);
    CHECK(empty.code == 0);
    CHECK(empty.out.find("MediaCache.dat  (none)") != std::string::npos);
    const Result missing = Dump({(folder.Path() / "nothing").string()}, nullptr);
    CHECK(missing.code == 1);
    CHECK(missing.err.find("does not exist") != std::string::npos);
}

TEST_CASE("CacheDump media prints one tab separated line per record")
{
    TestFolder folder("DumpMedia");
    BuildCache(folder.Path());
    const auto table = RetroSystemTable::Load(fs::path(RETRO_ASSETS_DIR) / "Data" / "Systems.json");
    REQUIRE(table.has_value());
    const std::string root = folder.Path().string();

    const Result all = Dump({root, "media"}, &*table);
    CHECK(all.code == 0);
    const std::vector<std::string> lines = Lines(all.out);
    REQUIRE(lines.size() == 6);
    const std::vector<std::string> first = Fields(lines[0]);
    REQUIRE(first.size() == 13);
    CHECK(first[0] == "snes");
    CHECK(first[1] == "Example Quest");
    CHECK(first[2] == "game");
    CHECK(first[3] == "BoxFront");
    CHECK(first[4] == "ScreenScraper");
    CHECK(first[5] == "us");
    CHECK(first[6] == "640");
    CHECK(first[7] == "480");
    CHECK(first[12] == "Example Quest/Type5.png");
    CHECK(Fields(lines[1])[9] == "F");
    CHECK(Fields(lines[2])[9] == "P");
    CHECK(Fields(lines[3])[2] == "system");
    CHECK(Fields(lines[5])[0] == "#9999");
    // The non-BMP character comes out as UTF-8.
    CHECK(Fields(lines[2])[1] == "Sample Game \xF0\x9F\x8E\xAE Two");

    CHECK(Lines(Dump({root, "media", "--system", "nes"}, &*table).out).size() == 1);
    CHECK(Lines(Dump({root, "media", "--game", "EXAMPLE"}, &*table).out).size() == 2);
    CHECK(Lines(Dump({root, "media", "--limit", "2"}, &*table).out).size() == 2);
    CHECK(Lines(Dump({root, "media", "--system", "snes", "--game", "quest", "--limit", "1"}, &*table).out).size() == 1);
    CHECK(Dump({root, "media", "--game", "nothing like this"}, &*table).out.empty());
}

TEST_CASE("CacheDump screenscraper prints one line per game")
{
    TestFolder folder("DumpShard");
    BuildCache(folder.Path());
    const std::string root = folder.Path().string();
    const Result result = Dump({root, "screenscraper", "snes"}, nullptr);
    CHECK(result.code == 0);
    const std::vector<std::string> lines = Lines(result.out);
    REQUIRE(lines.size() == 2);
    const std::vector<std::string> first = Fields(lines[0]);
    REQUIRE(first.size() == 7);
    CHECK(first[0] == "snes");
    CHECK(first[1] == "Example Quest");
    CHECK(first[2] == "12345");
    CHECK(first[3] == "4");
    CHECK(first[5] == "found");
    CHECK(first[6] == "4");
    CHECK(Fields(lines[1])[5] == "not found");
    CHECK(Lines(Dump({root, "screenscraper", "snes", "--game", "missing"}, nullptr).out).size() == 1);
    // A system without a file is an empty list.
    const Result none = Dump({root, "screenscraper", "gba"}, nullptr);
    CHECK(none.code == 0);
    CHECK(none.out.empty());
}

TEST_CASE("CacheDump verify says identical and exits 0, or names the first differing offset and exits 1")
{
    TestFolder folder("DumpVerify");
    BuildCache(folder.Path());
    const std::string root = folder.Path().string();
    const Result same = Dump({root, "verify"}, nullptr);
    CHECK(same.code == 0);
    CHECK(same.out.find("MediaCache.dat: identical (6 records") != std::string::npos);
    CHECK(same.out.find("ScreenScraperCache/snes.dat: identical (2 games") != std::string::npos);
    CHECK(same.out.find("All files identical.") != std::string::npos);

    SUBCASE("a file that does not parse")
    {
        const fs::path file = ScrapeCachePaths::ScreenScraperFile(folder.Path(), "nes");
        std::string bytes = CacheFileIo::ReadAll(file).value();
        Put(file, bytes + "x");
        const Result result = Dump({root, "verify"}, nullptr);
        CHECK(result.code == 1);
        CHECK(result.out.find("ScreenScraperCache/nes.dat: UNREADABLE") != std::string::npos);
        // The file is not touched.
        CHECK(CacheFileIo::ReadAll(file).value() == bytes + "x");
    }
    SUBCASE("a file of an old version is upgraded on write, so it differs")
    {
        std::vector<MediaRecord> records = TestScrapeCacheFiles::MixedRecords();
        const std::string old = TestScrapeCacheFiles::OldMediaFile(2, records, {});
        Put(ScrapeCachePaths::MediaCacheFile(folder.Path()), old);
        const Result result = Dump({root, "verify"}, nullptr);
        CHECK(result.code == 1);
        CHECK(result.out.find("MediaCache.dat: DIFFERENT: first differing byte at offset 7") != std::string::npos);
        CHECK(CacheFileIo::ReadAll(ScrapeCachePaths::MediaCacheFile(folder.Path())).value() == old);
    }
    SUBCASE("an old shard is reported as skipped")
    {
        const fs::path file = ScrapeCachePaths::ScreenScraperFile(folder.Path(), "nes");
        std::string bytes = CacheFileIo::ReadAll(file).value();
        bytes[7] = 3;
        Put(file, bytes);
        const Result result = Dump({root, "verify"}, nullptr);
        CHECK(result.out.find("ScreenScraperCache/nes.dat: skipped, version 3") != std::string::npos);
        CHECK(result.code == 0);
    }
}

TEST_CASE("CacheDump verify and summary never write into the cache")
{
    TestFolder folder("DumpReadOnly");
    BuildCache(folder.Path());
    std::vector<std::pair<fs::path, std::string>> before;
    for (const auto& entry : fs::recursive_directory_iterator(folder.Path()))
        if (entry.is_regular_file())
            before.emplace_back(entry.path(), CacheFileIo::ReadAll(entry.path()).value());
    Dump({folder.Path().string(), "verify"}, nullptr);
    Dump({folder.Path().string(), "summary"}, nullptr);
    Dump({folder.Path().string(), "media"}, nullptr);
    std::size_t after = 0;
    for (const auto& entry : fs::recursive_directory_iterator(folder.Path()))
        if (entry.is_regular_file())
        {
            ++after;
            bool found = false;
            for (const auto& [path, bytes] : before)
                if (path == entry.path())
                {
                    found = true;
                    CHECK(CacheFileIo::ReadAll(path).value() == bytes);
                }
            CHECK(found);
        }
    CHECK(after == before.size());
}

TEST_CASE("CacheDump usage errors exit 2")
{
    TestFolder folder("DumpUsage");
    const std::string root = folder.Path().string();
    CHECK(Dump({}, nullptr).code == 2);
    CHECK(Dump({"--limit"}, nullptr).code == 2);
    CHECK(Dump({root, "bogus"}, nullptr).code == 2);
    CHECK(Dump({root, "screenscraper"}, nullptr).code == 2);
    CHECK(Dump({root, "media", "--limit"}, nullptr).code == 2);
    CHECK(Dump({root, "media", "--limit", "many"}, nullptr).code == 2);
    CHECK(Dump({root, "media", "--nope", "x"}, nullptr).code == 2);
    CHECK(Dump({root, "summary", "--game", "x"}, nullptr).code == 2);
    CHECK(Dump({root, "screenscraper", "snes", "--system", "snes"}, nullptr).code == 2);
    const Result usage = Dump({}, nullptr);
    CHECK(usage.err.find("Usage: CacheDump") != std::string::npos);
}
