// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "GameNames/LaunchBoxIndexStore.h"
#include "Scraper/LaunchBox/LaunchBoxCandidate.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndex.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexBuilder.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexStore.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexTask.h"
#include "Scraper/LaunchBox/LaunchBoxImageUrl.h"
#include "Scraper/LaunchBox/LaunchBoxKeyTable.h"
#include "Scraper/LaunchBox/LaunchBoxMediaTypes.h"
#include "Scraper/LaunchBox/LaunchBoxNameKey.h"
#include "Scraper/LaunchBox/LaunchBoxRegions.h"
#include "Scraper/LaunchBox/LaunchBoxRequest.h"
#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Support/TestFolder.h"
#include "Support/TestLaunchBoxData.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

std::shared_ptr<const LaunchBoxImageIndex> BuildIndex(const std::filesystem::path& folder)
{
    TestLaunchBoxData::Write(folder);
    auto built = LaunchBoxImageIndexBuilder::Build(folder, nullptr);
    REQUIRE_MESSAGE(built.has_value(), (built ? "" : built.error().ToString()));
    return built->images;
}

LaunchBoxRequest Request(const std::string& name, GameImageMediaType type, std::vector<RegionEnum> regions = {})
{
    LaunchBoxRequest request;
    request.platformNames = {"Test Console"};
    request.gameName = name;
    request.mediaType = type;
    request.regionPriority = std::move(regions);
    return request;
}

std::vector<std::string> Files(const std::vector<LaunchBoxCandidate>& candidates)
{
    std::vector<std::string> files;
    for (const LaunchBoxCandidate& candidate : candidates)
        files.push_back(candidate.fileName);
    return files;
}

using Names = std::vector<std::string>;

void WriteBytes(const std::filesystem::path& file, const std::string& text)
{
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
}

void Hammer(const LaunchBoxResolver& resolver, std::atomic<int>& wrong)
{
    for (int i = 0; i < 2000; ++i)
    {
        const auto found = resolver.Resolve(Request("Mystic Quest", GameImageMediaType::BoxFront));
        if (!found || found->fileName != "a5.png" || resolver.ResolveAll(Request("Mystic Quest", GameImageMediaType::BoxFront)).size() != 5)
            ++wrong;
    }
}

} // namespace

TEST_CASE("The scraper's name key follows the old rules, not the list filter's")
{
    bool stripped = false;
    CHECK(LaunchBoxNameKey::Normalise("Mystic Quest (USA)", &stripped) == "mystic quest");
    CHECK(stripped);
    CHECK(LaunchBoxNameKey::Normalise("Mystic Quest", &stripped) == "mystic quest");
    CHECK_FALSE(stripped);
    // Several trailing groups go, one after the other; a group in the middle stays; an unclosed one stays.
    CHECK(LaunchBoxNameKey::Normalise("Game (a) (b)  ") == "game");
    CHECK(LaunchBoxNameKey::Normalise("Game (a) Part 2") == "game (a) part 2");
    CHECK(LaunchBoxNameKey::Normalise("Game (a") == "game (a");
    CHECK(LaunchBoxNameKey::Normalise("Game (a (b)") == "game");
    // Separator punctuation is a space either way: with a space before it, and absent on one side.
    CHECK(LaunchBoxNameKey::Normalise("Castle : Night") == "castle night");
    CHECK(LaunchBoxNameKey::Normalise("Castle: Night") == "castle night");
    CHECK(LaunchBoxNameKey::Normalise("Castle Night") == "castle night");
    CHECK(LaunchBoxNameKey::Normalise("Wait!? Yes; no, maybe") == "wait yes no maybe");
    // Other punctuation is kept: this is not the filter's fuzzy key.
    CHECK(LaunchBoxNameKey::Normalise("Don't Stop - Go & Run") == "don't stop - go & run");
    CHECK(LaunchBoxNameKey::Normalise("  Two \t  Spaces\n") == "two spaces");
    // Lower case reaches Latin-1, Latin Extended-A, Greek and Cyrillic; accents stay.
    CHECK(LaunchBoxNameKey::Normalise("\xC3\x89LAN \xC5\x81\xC3\x93" "D\xC5\xB9") == "\xC3\xA9lan \xC5\x82\xC3\xB3" "d\xC5\xBA");
    CHECK(LaunchBoxNameKey::Normalise("\xCE\x91\xCE\x92 \xD0\x98\xD0\x93\xD0\xA0\xD0\x90") == "\xCE\xB1\xCE\xB2 \xD0\xB8\xD0\xB3\xD1\x80\xD0\xB0");
    // The capital I with a dot becomes i and a combining dot (Qt's full mapping); full-width letters, Roman numeral forms and the Latin
    // Extended Additional letters are lower-cased too (found by comparing the index with the old tool's on a real dump).
    CHECK(LaunchBoxNameKey::Normalise("\xC4\xB0") == "i\xCC\x87");
    CHECK(LaunchBoxNameKey::Normalise("\xEF\xBC\xA1\xEF\xBC\xA2") == "\xEF\xBD\x81\xEF\xBD\x82");
    CHECK(LaunchBoxNameKey::Normalise("Part \xE2\x85\xA1") == "part \xE2\x85\xB1");
    CHECK(LaunchBoxNameKey::Normalise("\xE1\xB9\x80") == "\xE1\xB9\x81");
    // Invalid bytes survive unchanged.
    CHECK(LaunchBoxNameKey::Normalise("Caf\xE9 Bar") == "caf\xE9 bar");
    CHECK(LaunchBoxNameKey::GameKey("Arcade", "popeye") == "Arcade|popeye");
    CHECK(LaunchBoxNameKey::RomBaseName("D:/roms/mame/DKong.Zip") == "dkong");
    CHECK(LaunchBoxNameKey::RomBaseName("c:\\roms\\a.b.zip") == "a");
    CHECK(LaunchBoxNameKey::RomBaseName("plain") == "plain");
}

TEST_CASE("Every kind of image LaunchBox has maps to its types, and the others to none")
{
    using T = GameImageMediaType;
    struct Row
    {
        T type;
        std::vector<std::string_view> names;
    };
    const std::vector<Row> supported = {
        {T::Screenshot, {"Screenshot - Gameplay"}},
        {T::TitleScreen, {"Screenshot - Game Title"}},
        {T::GameSelectScreen, {"Screenshot - Game Select"}},
        {T::GameOverScreen, {"Screenshot - Game Over"}},
        {T::HighScoreScreen, {"Screenshot - High Scores"}},
        {T::BoxFront, {"Box - Front", "Box - Front - Reconstructed"}},
        {T::BoxBack, {"Box - Back", "Box - Back - Reconstructed"}},
        {T::BoxSpine, {"Box - Spine"}},
        {T::Box3D, {"Box - 3D"}},
        {T::CartFront, {"Cart - Front"}},
        {T::CartBack, {"Cart - Back"}},
        {T::Cart3D, {"Cart - 3D"}},
        {T::Disc, {"Disc"}},
        {T::ClearLogo, {"Clear Logo"}},
        {T::Marquee, {"Arcade - Marquee"}},
        {T::FanartBackground, {"Fanart - Background"}},
        {T::FanartBoxFront, {"Fanart - Box - Front"}},
        {T::FanartBoxBack, {"Fanart - Box - Back"}},
        {T::FanartCartFront, {"Fanart - Cart - Front"}},
        {T::FanartCartBack, {"Fanart - Cart - Back"}},
        {T::FanartDisc, {"Fanart - Disc"}},
        {T::FlyerFront, {"Advertisement Flyer - Front"}},
        {T::FlyerBack, {"Advertisement Flyer - Back"}},
        {T::ArcadeCabinet, {"Arcade - Cabinet"}},
        {T::ArcadeControlPanel, {"Arcade - Control Panel"}},
        {T::ArcadeControlsInfo, {"Arcade - Controls Information"}},
        {T::ArcadeCircuitBoard, {"Arcade - Circuit Board"}},
        {T::Banner, {"Banner"}},
        {T::Square, {"Square"}},
        {T::Poster, {"Poster"}},
        {T::Icon, {"Icon"}},
    };
    for (const Row& row : supported)
        CHECK(LaunchBoxMediaTypes::TypesFor(row.type) == row.names);
    int none = 0;
    for (int value = 0; value <= static_cast<int>(T::Icon); ++value)
    {
        bool listed = false;
        for (const Row& row : supported)
            listed = listed || static_cast<int>(row.type) == value;
        if (!listed)
        {
            CHECK(LaunchBoxMediaTypes::TypesFor(static_cast<T>(value)).empty());
            ++none;
        }
    }
    CHECK(supported.size() == 31);
    CHECK(none == 45 - 31);
}

TEST_CASE("LaunchBox region texts match the scraper's regions as the old tool matched them")
{
    using R = RegionEnum;
    CHECK(LaunchBoxRegions::Matches(R::World, ""));
    CHECK(LaunchBoxRegions::Matches(R::World, "World"));
    CHECK(LaunchBoxRegions::Matches(R::World, "world"));
    CHECK_FALSE(LaunchBoxRegions::Matches(R::World, "Japan"));
    CHECK(LaunchBoxRegions::Matches(R::Any, ""));
    CHECK_FALSE(LaunchBoxRegions::Matches(R::Any, "World"));
    for (const char* text : {"North America", "united states", "CANADA"})
        CHECK(LaunchBoxRegions::Matches(R::NorthAmerica, text));
    CHECK_FALSE(LaunchBoxRegions::Matches(R::NorthAmerica, ""));
    CHECK_FALSE(LaunchBoxRegions::Matches(R::NorthAmerica, "Europe"));
    CHECK(LaunchBoxRegions::Matches(R::Europe, "EUROPE"));
    CHECK(LaunchBoxRegions::Matches(R::Japan, "Japan"));
    CHECK_FALSE(LaunchBoxRegions::Matches(R::Japan, "Asia"));
    CHECK(LaunchBoxRegions::EffectiveOrder({}) == std::vector<R>{R::NorthAmerica, R::Europe, R::Japan, R::World});
    CHECK(LaunchBoxRegions::EffectiveOrder({R::Japan, R::World}) == std::vector<R>{R::Japan, R::World, R::NorthAmerica, R::Europe});
    CHECK(LaunchBoxRegions::EffectiveOrder({R::Any}) == std::vector<R>{R::Any, R::NorthAmerica, R::Europe, R::Japan, R::World});
}

TEST_CASE("An image address is the host and the file name, and a file name cannot change it")
{
    CHECK(LaunchBoxImageUrl::Build("fc565a3c-b013-4bbf-bf3b-fbd886385349.png") == "https://images.launchbox-app.com/fc565a3c-b013-4bbf-bf3b-fbd886385349.png");
    CHECK(LaunchBoxImageUrl::Build("a b?c#d/e.png") == "https://images.launchbox-app.com/a%20b%3Fc%23d%2Fe.png");
    CHECK(LaunchBoxImageUrl::Build("caf\xC3\xA9.jpg") == "https://images.launchbox-app.com/caf%C3%A9.jpg");
}

TEST_CASE("A key table finds its keys and refuses a damaged one")
{
    LaunchBoxKeyTable table;
    table.Add("pear", 4);
    table.Add("apple", 1);
    table.Add("fig", 3);
    table.Add("", 9);
    table.Freeze();
    CHECK(table.Find("apple") == 1);
    CHECK(table.Find("fig") == 3);
    CHECK(table.Find("pear") == 4);
    CHECK(table.Find("") == 9);
    CHECK(table.Find("fi") == 0);
    CHECK(table.Find("figs") == 0);
    CHECK(table.Find("zzz") == 0);

    LaunchBoxKeyTable copy;
    CHECK(copy.Assign(table.Pool(), table.Entries()));
    CHECK(copy.Find("fig") == 3);
    std::vector<LaunchBoxKeyTable::Entry> entries = table.Entries();
    entries[1].offset = 9999;
    LaunchBoxKeyTable bad;
    CHECK_FALSE(bad.Assign(table.Pool(), entries));
    entries = table.Entries();
    std::swap(entries[0], entries[3]);
    CHECK_FALSE(bad.Assign(table.Pool(), entries));
    CHECK(bad.Size() == 0);
}

TEST_CASE("The image index is built from the dump with the old key rules")
{
    TestFolder folder("LbImageIndex");
    const std::shared_ptr<const LaunchBoxImageIndex> index = BuildIndex(folder.Path());
    CHECK(index->GameKeyCount() == 9);
    CHECK(index->ArcadeRomCount() == 2);
    CHECK(index->ImageCount() == 12);
    CHECK(index->GamesWithImagesCount() == 5);

    // A game's own name beats the name with its "(...)" removed, whichever comes first; so does an alternate name; among equals the first stays.
    CHECK(index->FindGame("Test Console", "star raiders") == 5);
    CHECK(index->FindGame("Arcade", "popeye") == 4);
    CHECK(index->FindGame("Test Console", "mystic quest") == 1);
    CHECK(index->FindGame("Other Console", "mystic quest") == 9);
    CHECK(index->FindGame("Test Console", "mystery journey") == 1);
    CHECK(index->FindGame("Test Console", "quest") == 2);
    CHECK(index->FindGame("Test Console", "lost alias") == 0);
    CHECK(index->FindGame("Arcade", "mystic quest") == 0);
    CHECK(index->FindGame("Arcade", "dragon drop") == 8);

    // The arcade table is keyed by lower-case ROM name; the row of another platform and the game not in the dump are not there.
    CHECK(index->FindArcadeRom("dragdrop") == 8);
    CHECK(index->FindArcadeRom("popeye") == 4);
    CHECK(index->FindArcadeRom("nogame") == 0);
    CHECK(index->FindArcadeRom("other") == 0);

    // Images are grouped by game and keep the order of the file inside a group; a record without a usable id or with a bad CRC is handled.
    const auto images = index->ImagesOf(1);
    REQUIRE(images.size() == 8);
    CHECK(index->FileName(images[0]) == "a1.png");
    CHECK(index->TypeName(images[0]) == "Box - Front");
    CHECK(index->RegionName(images[0]) == "Europe");
    CHECK((images[0].flags & LaunchBoxImageIndex::HasCrcFlag) != 0);
    CHECK(images[0].crc == 111);
    CHECK(index->FileName(images[2]) == "a3.jpg");
    CHECK(index->RegionName(images[2]).empty());
    CHECK((images[2].flags & LaunchBoxImageIndex::HasCrcFlag) == 0);
    CHECK(images[4].crc == 4294967295u);
    CHECK(index->FileName(images[7]) == "bad name.png");
    CHECK((images[7].flags & LaunchBoxImageIndex::HasCrcFlag) == 0);
    CHECK(index->ImagesOf(2).size() == 1);
    CHECK(index->ImagesOf(77).size() == 1);
    CHECK(index->ImagesOf(0).empty());
    CHECK(index->ImagesOf(5).empty());
    CHECK(index->FindType("Clear Logo") >= 0);
    CHECK(index->FindType("Poster") == -1);
    CHECK(index->RegionMatches(images[4], RegionEnum::NorthAmerica));
    CHECK_FALSE(index->RegionMatches(images[4], RegionEnum::Europe));
    CHECK(index->RegionMatches(images[2], RegionEnum::World));
    CHECK(index->RegionMatches(images[2], RegionEnum::Any));
    CHECK(index->RegionMatches(images[6], RegionEnum::World));
    CHECK_FALSE(index->RegionMatches(images[6], RegionEnum::Any));
}

TEST_CASE("The image index file reads back the same and is refused when it is stale or damaged")
{
    TestFolder folder("LbImageIndexFile");
    const std::shared_ptr<const LaunchBoxImageIndex> index = BuildIndex(folder.Path());
    const std::filesystem::path file = folder.Path() / "index.rmidx";
    REQUIRE(index->Save(file).has_value());
    CHECK_FALSE(std::filesystem::exists(folder.Path() / "index.rmidx.part"));

    const LaunchBoxFiles::Stamp stamp = LaunchBoxFiles::StampOf(folder.Path());
    const auto loaded = LaunchBoxImageIndex::Load(file, &stamp);
    REQUIRE_MESSAGE(loaded.has_value(), (loaded ? "" : loaded.error().ToString()));
    CHECK((*loaded)->GameKeyCount() == index->GameKeyCount());
    CHECK((*loaded)->ImageCount() == index->ImageCount());
    CHECK((*loaded)->FindArcadeRom("dragdrop") == 8);
    CHECK((*loaded)->FindGame("Arcade", "popeye") == 4);
    const auto a = index->ImagesOf(1);
    const auto b = (*loaded)->ImagesOf(1);
    REQUIRE(a.size() == b.size());
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        CHECK(index->FileName(a[i]) == (*loaded)->FileName(b[i]));
        CHECK(index->RegionName(a[i]) == (*loaded)->RegionName(b[i]));
        CHECK(a[i].crc == b[i].crc);
    }
    CHECK(LaunchBoxImageIndex::Load(file, nullptr).has_value());

    LaunchBoxFiles::Stamp other = stamp;
    other.metadataSize += 1;
    CHECK_FALSE(LaunchBoxImageIndex::Load(file, &other).has_value());

    // Another version, a truncated file and flipped bytes in a table are all refused, never read as an index.
    std::string bytes;
    {
        std::ifstream in(file, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    std::string version = bytes;
    version[4] = 99;
    WriteBytes(file, version);
    CHECK_FALSE(LaunchBoxImageIndex::Load(file, nullptr).has_value());
    WriteBytes(file, bytes.substr(0, bytes.size() - 5));
    CHECK_FALSE(LaunchBoxImageIndex::Load(file, nullptr).has_value());
    WriteBytes(file, bytes.substr(0, bytes.size() / 2));
    CHECK_FALSE(LaunchBoxImageIndex::Load(file, nullptr).has_value());
    WriteBytes(file, "");
    CHECK_FALSE(LaunchBoxImageIndex::Load(file, nullptr).has_value());
    // Damage of every byte of the first 400 bytes (header, strings, start of the key table) never crashes the reader.
    for (std::size_t i = 0; i < 400 && i < bytes.size(); ++i)
    {
        std::string damaged = bytes;
        damaged[i] = static_cast<char>(damaged[i] ^ 0x5A);
        WriteBytes(file, damaged);
        const auto result = LaunchBoxImageIndex::Load(file, nullptr);
        if (result)
            CHECK((*result)->ImageCount() <= index->ImageCount() + 1000);
    }
}

TEST_CASE("The store keeps, loads or builds the index, and builds the list filter's name index in the same pass")
{
    TestFolder folder("LbImageStore");
    TestLaunchBoxData::Write(folder.Path());
    LaunchBoxImageIndexStore::Clear();
    LaunchBoxIndexStore::Clear();
    const std::filesystem::path file = LaunchBoxImageIndexStore::IndexFileOf(folder.Path());
    CHECK(file.filename() == "LaunchBoxImages.rmidx");

    auto first = LaunchBoxImageIndexStore::Get(folder.Path(), file, nullptr, nullptr);
    REQUIRE(first.has_value());
    CHECK(first->source == LaunchBoxImageIndexStore::Source::Built);
    CHECK(first->saveProblem.empty());
    CHECK(std::filesystem::is_regular_file(file));

    // The name index came out of the same pass: the filter's store has it already.
    bool built = true;
    const auto names = LaunchBoxIndexStore::Get(folder.Path(), nullptr, &built);
    REQUIRE(names.has_value());
    CHECK_FALSE(built);
    CHECK((*names)->GameCount() == 9);

    auto second = LaunchBoxImageIndexStore::Get(folder.Path(), file, nullptr, nullptr);
    REQUIRE(second.has_value());
    CHECK(second->source == LaunchBoxImageIndexStore::Source::Kept);
    CHECK(second->index == first->index);

    LaunchBoxImageIndexStore::Clear();
    auto third = LaunchBoxImageIndexStore::Get(folder.Path(), file, nullptr, nullptr);
    REQUIRE(third.has_value());
    CHECK(third->source == LaunchBoxImageIndexStore::Source::Loaded);
    CHECK(third->index->ImageCount() == 12);

    // New data (another size): built again, and the file is replaced.
    LaunchBoxImageIndexStore::Clear();
    {
        std::ofstream out(folder.Path() / "Metadata.xml", std::ios::binary | std::ios::trunc);
        out << TestLaunchBoxData::MetadataXml() << "<!-- more -->\n";
    }
    auto fourth = LaunchBoxImageIndexStore::Get(folder.Path(), file, nullptr, nullptr);
    REQUIRE(fourth.has_value());
    CHECK(fourth->source == LaunchBoxImageIndexStore::Source::Built);

    // A damaged index file is built again, never trusted.
    LaunchBoxImageIndexStore::Clear();
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << "garbage";
    }
    auto fifth = LaunchBoxImageIndexStore::Get(folder.Path(), file, nullptr, nullptr);
    REQUIRE(fifth.has_value());
    CHECK(fifth->source == LaunchBoxImageIndexStore::Source::Built);
    CHECK(LaunchBoxImageIndex::Load(file, nullptr).has_value());

    // No data: an error, and the old tool's files are not in the way (its names are different).
    TestFolder empty("LbImageStoreEmpty");
    CHECK_FALSE(LaunchBoxImageIndexStore::Get(empty.Path(), LaunchBoxImageIndexStore::IndexFileOf(empty.Path()), nullptr, nullptr).has_value());
    CHECK(std::string(LaunchBoxFiles::IndexFile) != "lbindex.dat");
    CHECK(std::string(LaunchBoxFiles::IndexFile) != "LaunchBoxNameIndex.cache");
    LaunchBoxImageIndexStore::Clear();
    LaunchBoxIndexStore::Clear();
}

TEST_CASE("Building the index can be cancelled, reports progress, and refuses damaged data")
{
    TestFolder folder("LbImageCancel");
    TestLaunchBoxData::Write(folder.Path());
    std::atomic<bool> cancel{true};
    const auto cancelled = LaunchBoxImageIndexBuilder::Build(folder.Path(), &cancel);
    REQUIRE_FALSE(cancelled.has_value());
    CHECK(cancelled.error().Message() == "cancelled");

    LaunchBoxProgress progress;
    const auto built = LaunchBoxImageIndexBuilder::Build(folder.Path(), nullptr, &progress);
    REQUIRE(built.has_value());
    CHECK(progress.Phase() == LaunchBoxPhase::ReadingData);
    CHECK(progress.Total() > 0);

    // Metadata.xml cut inside a tag.
    {
        std::ofstream out(folder.Path() / "Metadata.xml", std::ios::binary | std::ios::trunc);
        out << "<LaunchBox><Game><Name>Cut</Name><Data";
    }
    CHECK_FALSE(LaunchBoxImageIndexBuilder::Build(folder.Path(), nullptr).has_value());
    // No Metadata.xml at all.
    std::filesystem::remove(folder.Path() / "Metadata.xml");
    CHECK_FALSE(LaunchBoxImageIndexBuilder::Build(folder.Path(), nullptr).has_value());
}

TEST_CASE("The resolver picks the image as the old scraper did")
{
    TestFolder folder("LbResolver");
    const LaunchBoxResolver resolver(BuildIndex(folder.Path()), {RegionEnum::Europe});
    using R = RegionEnum;
    using T = GameImageMediaType;

    // The game by name: tags and case do not matter.
    CHECK(resolver.FindDatabaseId(Request("MYSTIC QUEST (USA)", T::BoxFront)) == 1);
    CHECK(resolver.FindDatabaseId(Request("Mystery Journey", T::BoxFront)) == 1);
    CHECK(resolver.FindDatabaseId(Request("Nothing Like It", T::BoxFront)) == 0);
    CHECK(resolver.FindDatabaseId(Request("", T::BoxFront)) == 0);

    // The request's own order, else the resolver's (Europe), and the last record of the region wins.
    const auto best = resolver.Resolve(Request("Mystic Quest", T::BoxFront, {R::NorthAmerica}));
    REQUIRE(best.has_value());
    CHECK(best->fileName == "a5.png");
    CHECK(best->url == "https://images.launchbox-app.com/a5.png");
    CHECK(best->crc == "4294967295");
    CHECK(best->region == "United States");
    CHECK(best->databaseId == 1);
    CHECK(best->typeName == "Box - Front");
    CHECK(resolver.Resolve(Request("Mystic Quest", T::BoxFront))->fileName == "a1.png");
    CHECK(resolver.Resolve(Request("Mystic Quest", T::BoxFront, {R::Europe}))->fileName == "a1.png");
    // No Japanese box: the fallback regions follow in the fixed order (North America first).
    CHECK(resolver.Resolve(Request("Mystic Quest", T::BoxFront, {R::Japan}))->fileName == "a5.png");
    // World is the record with no region (or the text World); a record without a CRC has none.
    const auto world = resolver.Resolve(Request("Mystic Quest", T::BoxFront, {R::World}));
    CHECK(world->fileName == "a3.jpg");
    CHECK(world->crc.empty());
    CHECK(world->region.empty());
    CHECK(resolver.Resolve(Request("Mystic Quest", T::BoxFront, {R::Any}))->fileName == "a3.jpg");
    CHECK(resolver.Resolve(Request("Mystic Quest", T::ClearLogo, {R::Europe}))->fileName == "b1.png");
    CHECK(resolver.Resolve(Request("Mystic Quest", T::Screenshot))->fileName == "c1.png");
    // A kind the game has none of, and kinds LaunchBox does not have.
    CHECK_FALSE(resolver.Resolve(Request("Mystic Quest", T::BoxBack)).has_value());
    CHECK_FALSE(resolver.Resolve(Request("Mystic Quest", T::MixV1)).has_value());
}

TEST_CASE("The resolver uses the plain type before its reconstructed twin, finds arcade games by ROM name and tries each platform")
{
    TestFolder folder("LbResolverMore");
    const LaunchBoxResolver resolver(BuildIndex(folder.Path()));
    using T = GameImageMediaType;

    // Game 2 has only a reconstructed back box: it is taken when there is no plain one. Game 1 has both fronts: the plain one wins even in
    // another region.
    const auto back = resolver.Resolve(Request("Mystic Quest: Dark Tower", T::BoxBack));
    REQUIRE(back.has_value());
    CHECK(back->fileName == "d1.png");
    CHECK(back->typeName == "Box - Back - Reconstructed");
    CHECK(resolver.Resolve(Request("Mystic Quest", T::BoxFront, {RegionEnum::NorthAmerica}))->typeName == "Box - Front");

    // The ROM name decides first on an arcade system, whatever the name says; a system that is not arcade does not use it.
    LaunchBoxRequest arcade = Request("Some Other Title", T::Marquee);
    arcade.platformNames = {"Arcade"};
    arcade.isArcade = true;
    arcade.romBaseName = LaunchBoxNameKey::RomBaseName("D:/Example/roms/mame/Dragdrop.zip");
    CHECK(resolver.FindDatabaseId(arcade) == 8);
    arcade.romBaseName = "popeye";
    const auto marquee = resolver.Resolve(arcade);
    REQUIRE(marquee.has_value());
    CHECK(marquee->databaseId == 4);
    CHECK(marquee->fileName == "m2.png");
    arcade.isArcade = false;
    CHECK(resolver.FindDatabaseId(arcade) == 0);
    // An unknown ROM falls back to the name.
    arcade.isArcade = true;
    arcade.romBaseName = "unknownrom";
    arcade.gameName = "Cosmic Pinball (Set 1)";
    CHECK(resolver.FindDatabaseId(arcade) == 7);
    // No LaunchBox platform for the system: nothing, ROM name or not.
    arcade.platformNames.clear();
    CHECK(resolver.FindDatabaseId(arcade) == 0);

    // Platform names are tried in order, the first that has the game decides.
    LaunchBoxRequest both = Request("Mystic Quest", T::Screenshot);
    both.platformNames = {"Other Console", "Test Console"};
    CHECK(resolver.FindDatabaseId(both) == 9);
    both.platformNames = {"No Such Console", "Test Console"};
    CHECK(resolver.FindDatabaseId(both) == 1);
}

TEST_CASE("The resolver lists every image of a kind in file order, or best first")
{
    TestFolder folder("LbResolverAll");
    const LaunchBoxResolver resolver(BuildIndex(folder.Path()));
    using T = GameImageMediaType;
    using R = RegionEnum;

    CHECK(Files(resolver.ResolveAll(Request("Mystic Quest", T::BoxFront))) == Names{"a1.png", "a2.png", "a3.jpg", "a4.png", "a5.png"});
    CHECK(Files(resolver.ResolveAll(Request("Mystic Quest", T::Disc))) == Names{"bad name.png"});
    const auto disc = resolver.ResolveAll(Request("Mystic Quest", T::Disc));
    REQUIRE(disc.size() == 1);
    CHECK(disc[0].url == "https://images.launchbox-app.com/bad%20name.png");
    CHECK(disc[0].crc.empty());
    CHECK(resolver.ResolveAll(Request("Mystic Quest", T::MixV2)).empty());
    CHECK(resolver.ResolveAll(Request("Unknown Game", T::BoxFront)).empty());

    // Best first: the region order, the latest of a region first, then the rest of the type, then the reconstructed type.
    CHECK(Files(resolver.Ranked(Request("Mystic Quest", T::BoxFront, {R::NorthAmerica}))) == Names{"a5.png", "a2.png", "a1.png", "a3.jpg", "a4.png"});
    CHECK(Files(resolver.Ranked(Request("Mystic Quest", T::BoxFront, {R::World}))).front() == "a3.jpg");
    CHECK(resolver.Ranked(Request("Unknown Game", T::BoxFront)).empty());
    // The first of the ranking is what Resolve returns, for every region order.
    for (const std::vector<R>& order : {std::vector<R>{}, {R::Europe}, {R::Japan}, {R::World}, {R::Any}, {R::Japan, R::Europe}})
    {
        const auto ranked = resolver.Ranked(Request("Mystic Quest", T::BoxFront, order));
        REQUIRE_FALSE(ranked.empty());
        CHECK(ranked.size() == 5);
        CHECK(ranked.front().fileName == resolver.Resolve(Request("Mystic Quest", T::BoxFront, order))->fileName);
    }
}

TEST_CASE("The resolver can be used by several threads at once")
{
    TestFolder folder("LbResolverThreads");
    const LaunchBoxResolver resolver(BuildIndex(folder.Path()), {RegionEnum::NorthAmerica});
    std::atomic<int> wrong{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t)
    {
        threads.emplace_back(Hammer, std::cref(resolver), std::ref(wrong));
    }
    for (std::thread& thread : threads)
        thread.join();
    CHECK(wrong == 0);
}

TEST_CASE("A request for a system takes the platform names and the ROM base name from the system table")
{
    RetroSystemInfo system;
    system.id = "mame";
    system.launchBoxNames = {"Arcade", "Sega Model 2"};
    system.isArcade = true;
    const LaunchBoxRequest request = LaunchBoxRequest::For(system, "Cosmic Pinball", "./Cosmic.Zip", GameImageMediaType::Marquee, {RegionEnum::Japan});
    CHECK(request.platformNames == Names{"Arcade", "Sega Model 2"});
    CHECK(request.isArcade);
    CHECK(request.romBaseName == "cosmic");
    CHECK(request.mediaType == GameImageMediaType::Marquee);
    CHECK(request.regionPriority == std::vector<RegionEnum>{RegionEnum::Japan});
}

TEST_CASE("The index task gives the index on a worker's behalf and reports an error as text")
{
    TestFolder folder("LbIndexTask");
    TestLaunchBoxData::Write(folder.Path());
    LaunchBoxImageIndexStore::Clear();
    LaunchBoxIndexStore::Clear();
    {
        LaunchBoxImageIndexTask task(folder.Path(), std::make_shared<LaunchBoxProgress>(), std::make_shared<std::atomic<bool>>(false));
        task.Run();
        REQUIRE(task.Index() != nullptr);
        CHECK(task.Source() == LaunchBoxImageIndexStore::Source::Built);
        CHECK(task.Error().empty());
        CHECK(task.SaveProblem().empty());
        CHECK_FALSE(task.WasCancelled());
    }
    {
        LaunchBoxImageIndexTask task(folder.Path(), std::make_shared<LaunchBoxProgress>(), std::make_shared<std::atomic<bool>>(false));
        task.SetIndexFile(folder.Path() / "elsewhere.rmidx");
        LaunchBoxImageIndexStore::Clear();
        task.Run();
        REQUIRE(task.Index() != nullptr);
        CHECK(std::filesystem::is_regular_file(folder.Path() / "elsewhere.rmidx"));
    }
    {
        LaunchBoxImageIndexStore::Clear();
        LaunchBoxImageIndexTask task(folder.Path() / "nothing", std::make_shared<LaunchBoxProgress>(), std::make_shared<std::atomic<bool>>(false));
        task.Run();
        CHECK(task.Index() == nullptr);
        CHECK_FALSE(task.Error().empty());
    }
    {
        LaunchBoxImageIndexStore::Clear();
        LaunchBoxImageIndexTask task(folder.Path(), std::make_shared<LaunchBoxProgress>(), std::make_shared<std::atomic<bool>>(true));
        task.SetIndexFile(folder.Path() / "cancelled.rmidx");
        task.Run();
        CHECK(task.Index() == nullptr);
        CHECK(task.WasCancelled());
    }
    LaunchBoxImageIndexStore::Clear();
    LaunchBoxIndexStore::Clear();
}
