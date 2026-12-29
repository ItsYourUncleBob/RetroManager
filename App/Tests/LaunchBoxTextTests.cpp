// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>

#include "Scraper/LaunchBox/LaunchBoxImageIndex.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexBuilder.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexStore.h"
#include "Scraper/LaunchBox/LaunchBoxRequest.h"
#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Scraper/Metadata/LaunchBoxTextSource.h"
#include "Support/TestFolder.h"
#include "Support/TestLaunchBoxData.h"
#include "Support/TestMetadataData.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

std::shared_ptr<const LaunchBoxImageIndex> BuildTextIndex(const std::filesystem::path& folder)
{
    TestMetadataData::WriteLaunchBox(folder);
    auto built = LaunchBoxImageIndexBuilder::Build(folder, nullptr);
    REQUIRE_MESSAGE(built.has_value(), (built ? "" : built.error().ToString()));
    return built->images;
}

std::string ReadAll(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void WriteAll(const std::filesystem::path& file, const std::string& bytes)
{
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << bytes;
}

LaunchBoxRequest Request(const std::string& name)
{
    LaunchBoxRequest request;
    request.platformNames = {"Test Console"};
    request.gameName = name;
    return request;
}

} // namespace

TEST_CASE("The builder collects the text of every game, the first record of an id counts")
{
    TestFolder folder("LbText");
    const auto index = BuildTextIndex(folder.Path());
    const auto text = index->Text();
    REQUIRE(text != nullptr);
    CHECK(text->Size() == 5);
    LaunchBoxTextIndex::Entry entry;
    REQUIRE(text->Find(1, entry));
    CHECK(entry.name == "Mystic Quest");
    // The reader decoded the XML entities; line endings are the cleaner's business.
    CHECK(entry.overview == "A made-up quest.\nSecond line & more");
    CHECK(entry.releaseDate == "1994-03-05T00:00:00-08:00");
    CHECK(entry.developer == "Example Works");
    CHECK(entry.publisher == "Fictional Games");
    CHECK(entry.genres == "Action;Adventure;Action");
    CHECK(entry.maxPlayers == 2);
    CHECK(entry.communityRating == doctest::Approx(4.0f));
    CHECK(entry.communityRatingCount == 50);
    REQUIRE(text->Find(2, entry));
    CHECK(entry.releaseDate == "1996");
    CHECK(entry.overview.empty());
    REQUIRE(text->Find(5, entry));
    CHECK(entry.developer == "First Maker");
    CHECK_FALSE(text->Find(6, entry));
    CHECK_FALSE(text->Find(0, entry));
    // The game table is as without text.
    CHECK(index->FindGame("Test Console", "mystic quest") == 1);
}

TEST_CASE("The text is converted to the game's forms")
{
    TestFolder folder("LbTextSource");
    const auto index = BuildTextIndex(folder.Path());
    const LaunchBoxResolver resolver(index);
    const LaunchBoxTextSource source(resolver, index->Text());

    const auto full = source.Find(Request("Mystic Quest"));
    REQUIRE(full.has_value());
    CHECK(full->name.value() == "Mystic Quest");
    CHECK(full->description.value() == "A made-up quest.\nSecond line & more");
    // 4.0 of 5.
    CHECK(full->rating.value() == doctest::Approx(0.8f));
    CHECK(full->releaseDate.value() == "19940305T000000");
    CHECK(full->developer.value() == "Example Works");
    CHECK(full->publisher.value() == "Fictional Games");
    CHECK(full->genre.value() == "Action, Adventure");
    CHECK(full->players.value() == "2");
    CHECK_FALSE(full->family.has_value());

    // A year only is 1 January of it; what is missing is not set.
    const auto year = source.Find(Request("Zeta Quest"));
    REQUIRE(year.has_value());
    CHECK(year->releaseDate.value() == "19960101T000000");
    CHECK(year->developer.value() == "Zeta Team");
    CHECK_FALSE(year->description.has_value());
    CHECK_FALSE(year->rating.has_value());
    CHECK_FALSE(year->players.has_value());

    // A rating of 0, a player count of 0 and a date that is not one are nothing, not zero.
    const auto quiet = source.Find(Request("Quiet Game"));
    REQUIRE(quiet.has_value());
    CHECK_FALSE(quiet->rating.has_value());
    CHECK_FALSE(quiet->players.has_value());
    CHECK_FALSE(quiet->releaseDate.has_value());
    CHECK(quiet->description.value() == "Only a description.");

    // A game that has only its name has the name.
    const auto lone = source.Find(Request("Lone Star"));
    REQUIRE(lone.has_value());
    CHECK(lone->name.value() == "Lone Star");
    CHECK(lone->description.has_value() == false);

    CHECK_FALSE(source.Find(Request("Nobody Made This")).has_value());
    LaunchBoxRequest elsewhere = Request("Mystic Quest");
    elsewhere.platformNames = {"Another Console"};
    CHECK_FALSE(source.Find(elsewhere).has_value());
    CHECK_FALSE(source.FindById(0).has_value());
}

TEST_CASE("The index file keeps the text apart: loading the images does not load it, asking for it reads it")
{
    TestFolder folder("LbTextFile");
    const auto built = BuildTextIndex(folder.Path());
    const std::filesystem::path file = folder.Path() / "index.rmidx";
    REQUIRE(built->Save(file).has_value());
    const LaunchBoxFiles::Stamp stamp = LaunchBoxFiles::StampOf(folder.Path());

    const auto loaded = LaunchBoxImageIndex::Load(file, &stamp);
    REQUIRE_MESSAGE(loaded.has_value(), (loaded ? "" : loaded.error().ToString()));
    CHECK((*loaded)->GameKeyCount() == built->GameKeyCount());
    CHECK((*loaded)->FindGame("Test Console", "mystic quest") == 1);

    std::weak_ptr<const LaunchBoxTextIndex> held;
    {
        std::string problem;
        const auto text = (*loaded)->Text(&problem);
        REQUIRE_MESSAGE(text != nullptr, problem);
        held = text;
        CHECK(text->Size() == 5);
        LaunchBoxTextIndex::Entry entry;
        REQUIRE(text->Find(1, entry));
        CHECK(entry.developer == "Example Works");
        // A second asker while the first holds it shares it.
        CHECK((*loaded)->Text() == text);
    }
    // Nobody holds it: the index does not keep it.
    CHECK(held.expired());
    CHECK((*loaded)->Text() != nullptr);

    // A built index keeps its text until it is told where the file is; then it lets go as well.
    std::weak_ptr<const LaunchBoxTextIndex> builtText = built->Text();
    CHECK_FALSE(builtText.expired());
    REQUIRE(built->ReleaseText(file));
    CHECK(builtText.expired());
    const auto again = built->Text();
    REQUIRE(again != nullptr);
    CHECK(again->Size() == 5);
}

TEST_CASE("A file of version 1 is built again; the text of a file that was replaced is refused")
{
    TestFolder folder("LbTextVersion");
    TestMetadataData::WriteLaunchBox(folder.Path());
    LaunchBoxImageIndexStore::Clear();
    const std::filesystem::path file = LaunchBoxImageIndexStore::IndexFileOf(folder.Path());
    auto first = LaunchBoxImageIndexStore::Get(folder.Path(), file, nullptr, nullptr);
    REQUIRE(first.has_value());
    CHECK(first->source == LaunchBoxImageIndexStore::Source::Built);
    CHECK(first->saveProblem.empty());
    // The session's index does not hold the text; it reads it from the file.
    std::weak_ptr<const LaunchBoxTextIndex> text = first->index->Text();
    CHECK(text.expired());
    REQUIRE(first->index->Text() != nullptr);

    // An index file of the old format: not read, the index is made again from Metadata.xml (no download).
    LaunchBoxImageIndexStore::Clear();
    std::string bytes = ReadAll(file);
    bytes[4] = 1;
    WriteAll(file, bytes);
    CHECK(static_cast<int>(LaunchBoxImageIndex::FormatVersion) == 2);
    CHECK_FALSE(LaunchBoxImageIndex::Load(file, nullptr).has_value());
    auto second = LaunchBoxImageIndexStore::Get(folder.Path(), file, nullptr, nullptr);
    REQUIRE(second.has_value());
    CHECK(second->source == LaunchBoxImageIndexStore::Source::Built);
    REQUIRE(second->index->Text() != nullptr);
    CHECK(second->index->Text()->Size() == 5);

    // Loaded from the file the next time; then the file is replaced by a build of other data: the old index says so instead of reading the wrong bytes.
    LaunchBoxImageIndexStore::Clear();
    auto third = LaunchBoxImageIndexStore::Get(folder.Path(), file, nullptr, nullptr);
    REQUIRE(third.has_value());
    CHECK(third->source == LaunchBoxImageIndexStore::Source::Loaded);
    {
        std::ofstream out(folder.Path() / "Metadata.xml", std::ios::binary | std::ios::trunc);
        out << TestMetadataData::MetadataXml() << "<!-- more -->\n";
    }
    const std::shared_ptr<const LaunchBoxImageIndex> old = third->index;
    LaunchBoxImageIndexStore::Clear();
    auto fourth = LaunchBoxImageIndexStore::Get(folder.Path(), file, nullptr, nullptr);
    REQUIRE(fourth.has_value());
    CHECK(fourth->source == LaunchBoxImageIndexStore::Source::Built);
    std::string problem;
    CHECK(old->Text(&problem) == nullptr);
    CHECK_FALSE(problem.empty());
    LaunchBoxImageIndexStore::Clear();
}

TEST_CASE("A damaged text section does not stop the image part, and the text says why it is not there")
{
    TestFolder folder("LbTextDamaged");
    const auto built = BuildTextIndex(folder.Path());
    const std::filesystem::path file = folder.Path() / "index.rmidx";
    REQUIRE(built->Save(file).has_value());
    const std::string bytes = ReadAll(file);
    // The text section is before the end marker; cut inside it: the file is truncated, which the loader refuses as a whole.
    WriteAll(file, bytes.substr(0, bytes.size() - 20));
    CHECK_FALSE(LaunchBoxImageIndex::Load(file, nullptr).has_value());
    // Flipped bytes inside the text records are caught when the text is read (an offset outside the pool), or read as other text; never a crash.
    for (std::size_t back = 30; back < 600 && back < bytes.size(); back += 7)
    {
        std::string damaged = bytes;
        damaged[damaged.size() - back] = static_cast<char>(damaged[damaged.size() - back] ^ 0x7F);
        WriteAll(file, damaged);
        const auto loaded = LaunchBoxImageIndex::Load(file, nullptr);
        if (loaded)
            (void)(*loaded)->Text();
    }
}

TEST_CASE("Building, saving and loading an index of 50,000 games with and without their text [perf]")
{
    char* value = nullptr;
    std::size_t length = 0;
    const bool enabled = _dupenv_s(&value, &length, "RETRO_PERF") == 0 && value != nullptr;
    std::free(value);
    if (!enabled)
        return;
    constexpr int Count = 50000;
    const std::string overview(600, 'x');
    TestFolder withText("LbTextPerfWith");
    TestFolder without("LbTextPerfWithout");
    const std::pair<const TestFolder*, bool> variants[] = {{&withText, true}, {&without, false}};
    const auto seconds = [](auto a, auto b) { return std::chrono::duration<double>(b - a).count(); };
    for (const auto& [folder, text] : variants)
    {
        std::filesystem::create_directories(folder->Path());
        {
            std::ofstream out(folder->Path() / "Metadata.xml", std::ios::binary | std::ios::trunc);
            out << "<?xml version=\"1.0\" standalone=\"yes\"?>\n<LaunchBox>\n";
            for (int i = 1; i <= Count; ++i)
            {
                out << "<Game><Name>Perf Game " << i << "</Name><DatabaseID>" << i << "</DatabaseID><Platform>Test Console</Platform>";
                if (text)
                    out << "<Overview>" << overview << "</Overview><ReleaseDate>1994-03-05T00:00:00-08:00</ReleaseDate><Developer>Example Works</Developer>"
                        << "<Publisher>Fictional Games</Publisher><Genres>Action;Adventure</Genres><MaxPlayers>2</MaxPlayers><CommunityRating>4.0</CommunityRating>";
                out << "</Game>\n";
            }
            out << "</LaunchBox>\n";
        }
        {
            std::ofstream out(folder->Path() / "Files.xml", std::ios::binary | std::ios::trunc);
            out << "<?xml version=\"1.0\" standalone=\"yes\"?>\n<LaunchBox>\n</LaunchBox>\n";
        }
        const auto t0 = std::chrono::steady_clock::now();
        auto built = LaunchBoxImageIndexBuilder::Build(folder->Path(), nullptr);
        REQUIRE(built.has_value());
        const auto t1 = std::chrono::steady_clock::now();
        const std::filesystem::path file = folder->Path() / "index.rmidx";
        REQUIRE(built->images->Save(file).has_value());
        const auto t2 = std::chrono::steady_clock::now();
        const LaunchBoxFiles::Stamp stamp = LaunchBoxFiles::StampOf(folder->Path());
        std::size_t loadedImages = 0;
        for (int i = 0; i < 10; ++i)
            loadedImages += LaunchBoxImageIndex::Load(file, &stamp).value()->GameKeyCount();
        const auto t3 = std::chrono::steady_clock::now();
        const auto loaded = LaunchBoxImageIndex::Load(file, &stamp);
        const auto t4 = std::chrono::steady_clock::now();
        const auto textIndex = (*loaded)->Text();
        const auto t5 = std::chrono::steady_clock::now();
        std::printf("  %s: Metadata.xml %.1f MB; build %.3f s; save %.3f s, index file %.1f MB; image part load %.4f s (mean of 10); text load %.3f s (%zu records)\n",
                    text ? "with text   " : "without text", static_cast<double>(std::filesystem::file_size(folder->Path() / "Metadata.xml")) / 1e6, seconds(t0, t1), seconds(t1, t2),
                    static_cast<double>(std::filesystem::file_size(file)) / 1e6, seconds(t2, t3) / 10, seconds(t4, t5), textIndex->Size());
        (void)loadedImages;
    }
}
