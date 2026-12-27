// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "Scraper/Cache/CacheFileIo.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/QtStreamWriter.h"
#include "Support/TestFolder.h"
#include "Support/TestScrapeCacheFiles.h"

using namespace RetroManager;
using RetroManagerTests::TestFolder;
using RetroManagerTests::TestScrapeCacheFiles;

namespace fs = std::filesystem;

namespace
{

std::string ReadFileBytes(const fs::path& path)
{
    return CacheFileIo::ReadAll(path).value();
}

void WriteFileBytes(const fs::path& path, const std::string& bytes)
{
    std::ofstream file(path, std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

std::size_t FileCount(const fs::path& folder)
{
    std::size_t count = 0;
    for (const auto& entry : fs::directory_iterator(folder))
        count += entry.is_regular_file() ? 1 : 0;
    return count;
}

} // namespace

TEST_CASE("A media cache that is saved and loaded gives the same records and the same bytes")
{
    TestFolder folder("MediaCacheRoundTrip");
    MediaCacheStore store(folder.Path());
    CHECK(store.Load().has_value()); // no file: empty
    CHECK(store.Size() == 0);
    for (const MediaRecord& record : TestScrapeCacheFiles::MixedRecords())
        store.AddRecord(record);
    CHECK(store.IsDirty());
    REQUIRE(store.Save().has_value());
    CHECK_FALSE(store.IsDirty());

    MediaCacheStore loaded(folder.Path());
    REQUIRE(loaded.Load().has_value());
    CHECK(loaded.LoadedVersion() == 4);
    REQUIRE(loaded.Size() == store.Size());
    auto left = store.Records().begin();
    auto right = loaded.Records().begin();
    for (; left != store.Records().end(); ++left, ++right)
        CHECK(left->second == right->second);
    // Loading and saving again changes nothing.
    CHECK(loaded.Serialize() == ReadFileBytes(folder.Path() / "MediaCache.dat"));
    CHECK(loaded.Serialize() == store.Serialize());
}

TEST_CASE("The first bytes of a media cache are the magic, the version and the count")
{
    MediaCacheStore store(fs::path("D:/Example/cache"));
    store.AddRecord(TestScrapeCacheFiles::GameRecord(21, "Example Quest", 5));
    const std::string bytes = store.Serialize();
    REQUIRE(bytes.size() > 12);
    CHECK(bytes.substr(0, 4) == "RMCX");
    CHECK(bytes.substr(4, 8) == std::string("\0\0\0\4\0\0\0\1", 8));
}

TEST_CASE("Null and empty strings, unknown enum integers and platforms are kept")
{
    MediaCacheStore store(fs::path("D:/Example/cache"));
    for (const MediaRecord& record : TestScrapeCacheFiles::MixedRecords())
        store.AddRecord(record);
    MediaCacheStore loaded(fs::path("D:/Example/cache"));
    REQUIRE(loaded.LoadFromBytes(store.Serialize()).has_value());
    const MediaRecord* peeked = loaded.GetRecord(3);
    REQUIRE(peeked != nullptr);
    CHECK(peeked->md5 == CacheString(""));
    CHECK(peeked->md5 != CacheString::Null());
    CHECK(peeked->storageLocation.isNull);
    CHECK(peeked->gameName.text == "Sample Game \xF0\x9F\x8E\xAE Two");
    const MediaRecord* unknown = loaded.GetRecord(6);
    REQUIRE(unknown != nullptr);
    CHECK(unknown->platform == 9999);
    CHECK(unknown->mediaType == 777);
    CHECK(unknown->source == 55);
    CHECK(loaded.Serialize() == store.Serialize());
}

TEST_CASE("Media cache files of versions 1 to 3 load with the right defaults and are written as version 4")
{
    std::vector<MediaRecord> records = TestScrapeCacheFiles::MixedRecords();
    records.resize(5);
    for (MediaRecord& record : records)
    {
        record.preferredForTypes.clear();
        record.preferredForSystemTypes.clear();
    }
    const std::vector<bool> preferred = {true, false, false, true, true};

    SUBCASE("version 1: no system or peeked fields; the preferred flag becomes the record's own type")
    {
        MediaCacheStore store(fs::path("D:/Example/cache"));
        REQUIRE(store.LoadFromBytes(TestScrapeCacheFiles::OldMediaFile(1, records, preferred)).has_value());
        CHECK(store.LoadedVersion() == 1);
        REQUIRE(store.Size() == 5);
        CHECK(store.GetRecord(1)->preferredForTypes == std::vector<std::int32_t>{5});
        CHECK(store.GetRecord(2)->preferredForTypes.empty());
        // The version had no system flag: a record that is a system record in `records` is a game record here.
        CHECK_FALSE(store.GetRecord(4)->isSystemMedia);
        CHECK(store.GetRecord(4)->preferredForTypes == std::vector<std::int32_t>{store.GetRecord(4)->mediaType});
        CHECK_FALSE(store.GetRecord(3)->isPeekedOnly);
    }
    SUBCASE("version 2: system fields")
    {
        MediaCacheStore store(fs::path("D:/Example/cache"));
        REQUIRE(store.LoadFromBytes(TestScrapeCacheFiles::OldMediaFile(2, records, preferred)).has_value());
        REQUIRE(store.Size() == 5);
        CHECK(store.GetRecord(4)->isSystemMedia);
        CHECK(store.GetRecord(4)->systemMediaType == 3);
        CHECK(store.GetRecord(4)->preferredForSystemTypes == std::vector<std::int32_t>{3});
        CHECK(store.GetRecord(4)->preferredForTypes.empty());
        CHECK_FALSE(store.GetRecord(3)->isPeekedOnly);
    }
    SUBCASE("version 3: peeked-only")
    {
        MediaCacheStore store(fs::path("D:/Example/cache"));
        REQUIRE(store.LoadFromBytes(TestScrapeCacheFiles::OldMediaFile(3, records, preferred)).has_value());
        REQUIRE(store.Size() == 5);
        CHECK(store.GetRecord(3)->isPeekedOnly);
        CHECK(store.GetRecord(3)->preferredForTypes.empty());
        CHECK(store.GetRecord(5)->preferredForSystemTypes == std::vector<std::int32_t>{0});
        // Saved as version 4 and read again unchanged.
        const std::string rewritten = store.Serialize();
        CHECK(rewritten.substr(4, 4) == std::string("\0\0\0\4", 4));
        MediaCacheStore again(fs::path("D:/Example/cache"));
        REQUIRE(again.LoadFromBytes(rewritten).has_value());
        CHECK(again.LoadedVersion() == 4);
        CHECK(again.Serialize() == rewritten);
    }
}

TEST_CASE("A media cache file that cannot be read is an error and is never overwritten")
{
    TestFolder folder("MediaCacheUnreadable");
    const fs::path file = folder.Path() / "MediaCache.dat";
    MediaCacheStore good(folder.Path());
    for (const MediaRecord& record : TestScrapeCacheFiles::MixedRecords())
        good.AddRecord(record);
    const std::string goodBytes = good.Serialize();

    std::string content;
    SUBCASE("another magic")
    {
        content = goodBytes;
        content[0] = 'X';
    }
    SUBCASE("a newer version")
    {
        content = goodBytes;
        content[7] = 5;
    }
    SUBCASE("version 0")
    {
        content = goodBytes;
        content[7] = 0;
    }
    SUBCASE("truncated in the middle of a record")
    {
        content = goodBytes.substr(0, goodBytes.size() / 2);
    }
    SUBCASE("bytes after the last record")
    {
        content = goodBytes + "junk";
    }
    SUBCASE("not a cache at all")
    {
        content = "hello";
    }
    WriteFileBytes(file, content);

    MediaCacheStore store(folder.Path());
    const std::expected<void, GenericData::Error> loaded = store.Load();
    REQUIRE_FALSE(loaded.has_value());
    CHECK(loaded.error().Message().find("will not be overwritten") != std::string_view::npos);
    CHECK(store.Size() == 0);
    CHECK(store.LoadError() != nullptr);

    store.AddRecord(TestScrapeCacheFiles::GameRecord(21, "Another Game", 1));
    const std::expected<void, GenericData::Error> saved = store.Save();
    REQUIRE_FALSE(saved.has_value());
    CHECK(saved.error().Message().find("Refusing to save") != std::string_view::npos);
    CHECK(ReadFileBytes(file) == content);
    CHECK(FileCount(folder.Path()) == 1);
}

TEST_CASE("A media cache cut at any byte is an error")
{
    MediaCacheStore good(fs::path("D:/Example/cache"));
    for (const MediaRecord& record : TestScrapeCacheFiles::MixedRecords())
        good.AddRecord(record);
    const std::string bytes = good.Serialize();
    for (std::size_t length = 0; length < bytes.size(); ++length)
    {
        MediaCacheStore store(fs::path("D:/Example/cache"));
        const std::expected<void, GenericData::Error> loaded = store.LoadFromBytes(std::string_view(bytes).substr(0, length));
        REQUIRE_MESSAGE(!loaded.has_value(), "length " << length);
        CHECK(store.Size() == 0);
    }
}

TEST_CASE("A media cache with absurd counts is an error without a huge allocation")
{
    QtStreamWriter writer;
    writer.WriteU32(MediaCacheStore::Magic);
    writer.WriteU32(4);
    writer.WriteU32(0xFFFFFFF0u);
    MediaCacheStore store(fs::path("D:/Example/cache"));
    CHECK_FALSE(store.LoadFromBytes(writer.Bytes()).has_value());

    // A preferred list that claims more entries than there are bytes.
    MediaCacheStore good(fs::path("D:/Example/cache"));
    good.AddRecord(TestScrapeCacheFiles::GameRecord(21, "Example Quest", 5));
    std::string bytes = good.Serialize();
    bytes.replace(bytes.size() - 8, 4, std::string("\x7F\xFF\xFF\xFF", 4));
    CHECK_FALSE(store.LoadFromBytes(bytes).has_value());
}

TEST_CASE("A missing media cache is an empty store; a save is atomic and leaves no temporary file")
{
    TestFolder folder("MediaCacheAtomic");
    const fs::path root = folder.Path() / "nested" / "cache";
    MediaCacheStore store(root);
    REQUIRE(store.Load().has_value());
    CHECK(store.LoadedVersion() == 0);
    store.AddRecord(TestScrapeCacheFiles::GameRecord(21, "Example Quest", 5));
    REQUIRE(store.Save().has_value()); // creates the folder
    CHECK(FileCount(root) == 1);
    CHECK(fs::exists(root / "MediaCache.dat"));
    store.AddRecord(TestScrapeCacheFiles::GameRecord(21, "Example Quest", 6));
    REQUIRE(store.Save().has_value());
    CHECK(FileCount(root) == 1);

    MediaCacheStore again(root);
    REQUIRE(again.Load().has_value());
    CHECK(again.Size() == 2);
}

TEST_CASE("A failed save removes its temporary file and leaves the old file")
{
    TestFolder folder("MediaCacheSaveFails");
    // The destination is a folder: the rename cannot replace it.
    fs::create_directories(folder.Path() / "MediaCache.dat");
    MediaCacheStore store(folder.Path());
    store.AddRecord(TestScrapeCacheFiles::GameRecord(21, "Example Quest", 5));
    CHECK_FALSE(store.Save().has_value());
    CHECK(store.IsDirty());
    CHECK(fs::is_directory(folder.Path() / "MediaCache.dat"));
    std::size_t entries = 0;
    for (const auto& entry : fs::directory_iterator(folder.Path()))
    {
        (void)entry;
        ++entries;
    }
    CHECK(entries == 1);
}

TEST_CASE("Media cache lookups by game, type, URL and CRC")
{
    MediaCacheStore store(fs::path("D:/Example/cache"));
    MediaRecord a = TestScrapeCacheFiles::GameRecord(21, "Example Quest", 5);
    a.sourceUrl = CacheString("https://images.example.invalid/one");
    a.crc = CacheString("aaaa0001");
    MediaRecord b = TestScrapeCacheFiles::GameRecord(21, "Example Quest", 5);
    b.crc = CacheString("bbbb0002");
    MediaRecord peekedSameUrl = TestScrapeCacheFiles::GameRecord(21, "Example Quest", 6);
    peekedSameUrl.sourceUrl = a.sourceUrl;
    peekedSameUrl.isPeekedOnly = true;
    MediaRecord otherPlatform = TestScrapeCacheFiles::GameRecord(17, "Example Quest", 5);
    otherPlatform.crc = CacheString("cccc0003");
    otherPlatform.sourceUrl = a.sourceUrl;
    const std::uint64_t idA = store.AddRecord(a);
    const std::uint64_t idB = store.AddRecord(b);
    const std::uint64_t idPeeked = store.AddRecord(peekedSameUrl);
    store.AddRecord(otherPlatform);
    store.AddRecord(TestScrapeCacheFiles::SystemRecord(21, 2));
    CHECK(idA == 1);
    CHECK(idB == 2);

    CHECK(store.RecordsForGame(21, "Example Quest").size() == 3);
    CHECK(store.RecordsForGame(17, "Example Quest").size() == 1);
    CHECK(store.RecordsForGame(21, "example quest").empty()); // the name is exact
    CHECK(store.RecordsForGameAndType(21, "Example Quest", 5).size() == 2);
    CHECK(store.CountForGameAndType(21, "Example Quest", 6) == 0); // peeked-only does not count
    CHECK(store.CountForGameAndType(21, "Example Quest", 5) == 2);
    CHECK(store.RecordsForSystemAndType(21, 2).size() == 1);
    CHECK(store.CountForSystemAndType(21, 3) == 0);
    CHECK(store.RecordsForGame(21, "").size() == 1); // the system record is indexed under the empty name too

    CHECK(store.FindByUrlOrCrc("https://images.example.invalid/one", "", 21)->id == idA);
    CHECK(store.FindByUrlOrCrc("", "bbbb0002", 21)->id == idB);
    // The URL wins when both are given; a CRC is tried when the URL has no match.
    CHECK(store.FindByUrlOrCrc("https://images.example.invalid/one", "bbbb0002", 21)->id == idA);
    CHECK(store.FindByUrlOrCrc("https://images.example.invalid/none", "bbbb0002", 21)->id == idB);
    // Another platform never matches.
    CHECK(store.FindByUrlOrCrc("", "bbbb0002", 17) == nullptr);
    CHECK(store.FindByUrlOrCrc("https://images.example.invalid/one", "", 17)->platform == 17);
    CHECK(store.FindByUrlOrCrc("", "", 21) == nullptr);
    // Peeked-only records can be skipped: the first record with this URL in platform 21 is a real one, so make a lookup that only the peeked matches.
    MediaRecord onlyPeeked = TestScrapeCacheFiles::GameRecord(21, "Other Game", 6);
    onlyPeeked.sourceUrl = CacheString("https://images.example.invalid/peek");
    onlyPeeked.crc = CacheString::Null();
    onlyPeeked.isPeekedOnly = true;
    store.AddRecord(onlyPeeked);
    CHECK(store.FindByUrlOrCrc("https://images.example.invalid/peek", "", 21, true) != nullptr);
    CHECK(store.FindByUrlOrCrc("https://images.example.invalid/peek", "", 21, false) == nullptr);
    (void)idPeeked;
}

TEST_CASE("Peeked candidates are added once")
{
    MediaCacheStore store(fs::path("D:/Example/cache"));
    MediaRecord candidate = TestScrapeCacheFiles::GameRecord(21, "Example Quest", 5);
    candidate.crc = CacheString("dddd0004");
    const std::optional<std::uint64_t> first = store.AddPeekedIfUnknown(candidate);
    REQUIRE(first.has_value());
    const MediaRecord* added = store.GetRecord(*first);
    CHECK(added->isPeekedOnly);
    CHECK(added->storageLocation.isNull);
    CHECK(added->fileSize == 0);
    CHECK_FALSE(store.AddPeekedIfUnknown(candidate).has_value());
    CHECK(store.Size() == 1);
}

TEST_CASE("Pinning a record for a slot clears the slot on the other records of the game")
{
    MediaCacheStore store(fs::path("D:/Example/cache"));
    const std::uint64_t a = store.AddRecord(TestScrapeCacheFiles::GameRecord(21, "Example Quest", 5));
    const std::uint64_t b = store.AddRecord(TestScrapeCacheFiles::GameRecord(21, "Example Quest", 6));
    const std::uint64_t c = store.AddRecord(TestScrapeCacheFiles::GameRecord(21, "Another Game", 5));
    const std::uint64_t system1 = store.AddRecord(TestScrapeCacheFiles::SystemRecord(21, 0));
    const std::uint64_t system2 = store.AddRecord(TestScrapeCacheFiles::SystemRecord(21, 0));

    CHECK(store.SetPreferredForSlot(a, 10, true));
    CHECK(store.GetRecord(a)->IsPreferredFor(10));
    CHECK(store.SetPreferredForSlot(b, 10, true));
    CHECK_FALSE(store.GetRecord(a)->IsPreferredFor(10));
    CHECK(store.GetRecord(b)->IsPreferredFor(10));
    CHECK(store.SetPreferredForSlot(c, 10, true)); // another game: untouched
    CHECK(store.GetRecord(b)->IsPreferredFor(10));
    CHECK(store.SetPreferredForSlot(b, 10, false));
    CHECK_FALSE(store.GetRecord(b)->IsPreferredAny());
    CHECK_FALSE(store.SetPreferredForSlot(system1, 1, true)); // wrong kind
    CHECK_FALSE(store.SetPreferredForSlot(999, 1, true));

    CHECK(store.SetSystemPreferredForSlot(system1, 0, true));
    CHECK(store.SetSystemPreferredForSlot(system2, 0, true));
    CHECK_FALSE(store.GetRecord(system1)->IsPreferredForSystem(0));
    CHECK(store.GetRecord(system2)->IsPreferredForSystem(0));
    CHECK_FALSE(store.SetSystemPreferredForSlot(a, 0, true));

    CHECK(store.SetPreferred(a, true)); // for its own type, 5
    CHECK(store.GetRecord(a)->IsPreferredFor(5));
    CHECK(store.SetPreferred(system1, true));
    CHECK(store.GetRecord(system1)->IsPreferredForSystem(0));
    CHECK_FALSE(store.SetPreferred(999, true));
}

TEST_CASE("Records can be updated and removed; the order of the others does not change")
{
    TestFolder folder("MediaCacheRemove");
    MediaCacheStore store(folder.Path());
    std::vector<std::uint64_t> ids;
    for (int i = 0; i < 5; ++i)
    {
        MediaRecord record = TestScrapeCacheFiles::GameRecord(21, "Game " + std::to_string(i), 5);
        record.crc = CacheString("0000000" + std::to_string(i));
        ids.push_back(store.AddRecord(record));
    }
    CHECK(store.UpdateStorageLocation(ids[1], "Game 1/Moved.png"));
    CHECK(store.GetRecord(ids[1])->storageLocation.text == "Game 1/Moved.png");
    CHECK_FALSE(store.UpdateStorageLocation(999, "x"));
    CHECK(store.RemoveRecord(ids[2]));
    CHECK_FALSE(store.RemoveRecord(ids[2]));
    CHECK(store.RecordsForGame(21, "Game 2").empty());
    CHECK(store.FindByUrlOrCrc("", store.GetRecord(ids[3])->crc.text, 21)->id == ids[3]);
    REQUIRE(store.Save().has_value());

    MediaCacheStore loaded(folder.Path());
    REQUIRE(loaded.Load().has_value());
    REQUIRE(loaded.Size() == 4);
    std::vector<std::string> names;
    for (const auto& [id, record] : loaded.Records())
        names.push_back(record.gameName.text);
    CHECK(names == std::vector<std::string>{"Game 0", "Game 1", "Game 3", "Game 4"});
    // A new record goes last.
    loaded.AddRecord(TestScrapeCacheFiles::GameRecord(21, "Game 9", 5));
    CHECK(loaded.Records().rbegin()->second.gameName.text == "Game 9");
}

TEST_CASE("Changing one record changes only its bytes and appends new records")
{
    MediaCacheStore store(fs::path("D:/Example/cache"));
    for (const MediaRecord& record : TestScrapeCacheFiles::MixedRecords())
        store.AddRecord(record);
    const std::string before = store.Serialize();
    MediaCacheStore loaded(fs::path("D:/Example/cache"));
    REQUIRE(loaded.LoadFromBytes(before).has_value());
    loaded.AddRecord(TestScrapeCacheFiles::GameRecord(21, "Newest Game", 5));
    const std::string after = loaded.Serialize();
    // The count differs, everything before the new record is the same.
    CHECK(after.substr(12, before.size() - 12) == before.substr(12));
    CHECK(after.size() > before.size());
}
