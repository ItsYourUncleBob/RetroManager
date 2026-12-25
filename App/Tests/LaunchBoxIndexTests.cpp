// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include "GameNames/LaunchBoxIndexBuilder.h"
#include "GameNames/LaunchBoxIndexStore.h"
#include "GameNames/LaunchBoxRecordReader.h"
#include "Support/TestFolder.h"
#include "Support/TestImportProject.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// A small made-up Metadata.xml: two platforms, an alternate name, a game that is too short to be a key, entities, a comment, CDATA, a self
// closing element, a record type the index does not use.
const char* const MetadataXml =
    "<?xml version=\"1.0\" standalone=\"yes\"?>\n"
    "<LaunchBox>\n"
    "  <!-- a comment <Game> that is not one -->\n"
    "  <Game>\n"
    "    <Name>Mystic Quest</Name>\n"
    "    <Overview>Some text &amp; more &lt;b&gt; and <![CDATA[<raw>]]> and &#233; &#x41;</Overview>\n"
    "    <DatabaseID>1</DatabaseID>\n"
    "    <Platform>Test Console</Platform>\n"
    "    <Genres />\n"
    "  </Game>\n"
    "  <Game><Name>Mystic Quest 2: Dark Tower</Name><DatabaseID>2</DatabaseID><Platform>Test Console</Platform></Game>\n"
    "  <Game><Name>Mystic Quest</Name><DatabaseID>3</DatabaseID><Platform>Other Console</Platform></Game>\n"
    "  <Game><Name>Ab</Name><DatabaseID>4</DatabaseID><Platform>Test Console</Platform></Game>\n"
    "  <Game><Name>Quest of Tea &amp; Biscuits</Name><DatabaseID>5</DatabaseID><Platform>Test Console</Platform></Game>\n"
    "  <Game><Name>Crowded Name</Name><DatabaseID>6</DatabaseID><Platform>Test Console</Platform></Game>\n"
    "  <Game><Name>Crowded Name</Name><DatabaseID>7</DatabaseID><Platform>Test Console</Platform></Game>\n"
    "  <Game><Name>Crowded Name</Name><DatabaseID>8</DatabaseID><Platform>Test Console</Platform></Game>\n"
    "  <Game><Name>Crowded Name</Name><DatabaseID>9</DatabaseID><Platform>Test Console</Platform></Game>\n"
    "  <Game><Name>The Of</Name><DatabaseID>10</DatabaseID><Platform>Test Console</Platform></Game>\n"
    "  <Game><Name>Dark Journey</Name><DatabaseID>11</DatabaseID><Platform>Test Console</Platform></Game>\n"
    "  <GameImage><FileName>x.png</FileName><DatabaseID>1</DatabaseID></GameImage>\n"
    "  <GameAlternateName><AlternateName>Mystery Journey</AlternateName><DatabaseID>1</DatabaseID></GameAlternateName>\n"
    "  <GameAlternateName><AlternateName>Dark Journey</AlternateName><DatabaseID>1</DatabaseID><Region>Europe</Region></GameAlternateName>\n"
    "  <GameAlternateName><AlternateName>Lost Alias</AlternateName><DatabaseID>999</DatabaseID></GameAlternateName>\n"
    "</LaunchBox>\n";

const char* const FilesXml =
    "<?xml version=\"1.0\" standalone=\"yes\"?>\n"
    "<LaunchBox>\n"
    "  <File><Platform>Arcade</Platform><FileName>mystq</FileName><GameName>Mystic Quest</GameName></File>\n"
    "  <File><Platform>Test Console</Platform><FileName>other</FileName><GameName>Dark Journey</GameName></File>\n"
    "</LaunchBox>\n";

class CollectingSink : public LaunchBoxRecordSink
{
public:
    bool WantsField(std::string_view recordType, std::string_view field) const override { return recordType == "Game" && (field == "Name" || field == "Overview"); }
    void OnRecord(const LaunchBoxRecord& record) override { records.push_back(record); }
    std::vector<LaunchBoxRecord> records;
};

std::shared_ptr<const LaunchBoxNameIndex> BuildFrom(const std::filesystem::path& folder, bool withFiles = true)
{
    TestImportProject::WriteText(folder / "Metadata.xml", MetadataXml);
    if (withFiles)
        TestImportProject::WriteText(folder / "Files.xml", FilesXml);
    auto index = LaunchBoxIndexBuilder::Build(folder, nullptr);
    REQUIRE_MESSAGE(index.has_value(), (index ? "" : index.error().ToString()));
    return *index;
}

} // namespace

TEST_CASE("The LaunchBox record reader reads flat records as a stream")
{
    DatCharReader input{std::string_view(MetadataXml)};
    CollectingSink sink;
    const LaunchBoxReadResult result = LaunchBoxRecordReader::Read(input, sink, nullptr);
    CHECK_FALSE(result.damaged);
    CHECK_FALSE(result.cancelled);
    // 11 games, one image, 3 alternate names.
    CHECK(result.records == 15);
    REQUIRE(sink.records.size() == 15);
    const LaunchBoxRecord& first = sink.records[0];
    CHECK(first.type == "Game");
    // Only the wanted fields, in file order; entities, CDATA and character references are decoded; the comment is not a record.
    REQUIRE(first.fields.size() == 2);
    CHECK(first.Field("Name") == "Mystic Quest");
    CHECK(first.Field("Overview") == "Some text & more <b> and <raw> and \xC3\xA9 A");
    CHECK(first.Field("DatabaseID").empty());
    CHECK(sink.records[4].Field("Name") == "Quest of Tea & Biscuits");
    CHECK(sink.records[11].type == "GameImage");
    CHECK(sink.records[11].fields.empty());
}

TEST_CASE("The LaunchBox record reader copes with damage and with a cancel")
{
    CollectingSink sink;
    {
        DatCharReader input{std::string_view("<LaunchBox><Game><Name>Cut Off</Name><Data")};
        const LaunchBoxReadResult result = LaunchBoxRecordReader::Read(input, sink, nullptr);
        CHECK(result.damaged);
        CHECK(sink.records.empty());
    }
    {
        DatCharReader input{std::string_view("<LaunchBox><Game><Name>One</Name></Game><Game><Name>Two</Name></Game></LaunchBox>")};
        const LaunchBoxReadResult result = LaunchBoxRecordReader::Read(input, sink, nullptr);
        CHECK_FALSE(result.damaged);
        CHECK(result.records == 2);
    }
    {
        std::atomic<bool> cancel{true};
        DatCharReader input{std::string_view("<LaunchBox><Game><Name>One</Name></Game></LaunchBox>")};
        CHECK(LaunchBoxRecordReader::Read(input, sink, &cancel).cancelled);
    }
}

TEST_CASE("The LaunchBox index resolves titles to ids by platform")
{
    TestFolder folder("LaunchBoxIndex");
    const std::shared_ptr<const LaunchBoxNameIndex> index = BuildFrom(folder.Path());
    CHECK(index->GameCount() == 11);
    const std::vector<std::string> test = {"Test Console"};
    const std::vector<std::string> other = {"Other Console"};
    const std::vector<std::string> both = {"Other Console", "Test Console"};
    // Tags, case and punctuation do not matter; the name is the normalised one.
    CHECK(index->ResolveIds(test, "Mystic Quest (USA) (Rev 1)") == std::vector<std::int32_t>{1});
    CHECK(index->ResolveIds(test, "MYSTIC QUEST!") == std::vector<std::int32_t>{1});
    CHECK(index->ResolveIds(other, "Mystic Quest") == std::vector<std::int32_t>{3});
    // Every platform of the list is searched, in order.
    CHECK(index->ResolveIds(both, "Mystic Quest") == std::vector<std::int32_t>{3, 1});
    CHECK(index->ResolveIds(test, "Mystic Quest 2: Dark Tower") == std::vector<std::int32_t>{2});
    CHECK(index->ResolveIds(test, "Quest of Tea and Biscuits") == std::vector<std::int32_t>{5});
    // A trailing article and alternates are handled like the matcher does.
    CHECK(index->ResolveIds(test, "Mystic Quest, The") == std::vector<std::int32_t>{1});
    CHECK(index->ResolveIds(test, "Nothing Here / Mystic Quest") == std::vector<std::int32_t>{1});
    CHECK(index->ResolveIds(test, "Not In LaunchBox").empty());
    CHECK(index->ResolveIds({"No Such Platform"}, "Mystic Quest").empty());
    // Alternate names resolve too, but a game's own name wins over another game's alternate name: id 11 owns "Dark Journey".
    CHECK(index->ResolveIds(test, "Mystery Journey") == std::vector<std::int32_t>{1});
    CHECK(index->ResolveIds(test, "Dark Journey") == std::vector<std::int32_t>{11});
    // Dropped as too ambiguous: under four characters, noise words only, shared by more than three games.
    CHECK(index->ResolveIds(test, "Ab").empty());
    CHECK(index->ResolveIds(test, "The Of").empty());
    CHECK(index->ResolveIds(test, "Crowded Name").empty());
    // The arcade ROM name decides first.
    CHECK(index->ResolveIds(test, "No Such Title", "MYSTQ") == std::vector<std::int32_t>{1});
    CHECK(index->ResolveIds(test, "Dark Tower", "unknownrom") == std::vector<std::int32_t>{});
    CHECK(index->ArcadeFileCount() == 1);
    CHECK(index->GameName(2) == "Mystic Quest 2: Dark Tower");
    CHECK(index->PlatformName(3) == "Other Console");
    CHECK(index->GameName(12345).empty());
}

TEST_CASE("The LaunchBox index lists the names of a game")
{
    TestFolder folder("LaunchBoxAliases");
    const std::shared_ptr<const LaunchBoxNameIndex> index = BuildFrom(folder.Path());
    const std::vector<std::string> test = {"Test Console"};
    CHECK(index->AliasNames(test, {1}) == std::vector<std::string>{"mystery journey", "mystic quest"});
    // Not for a game of another platform.
    CHECK(index->AliasNames({"Other Console"}, {1}).empty());
    CHECK(index->AliasNames(test, {1, 3}) == std::vector<std::string>{"mystery journey", "mystic quest"});
    CHECK(index->AliasNames(test, {4242}).empty());
}

TEST_CASE("The LaunchBox index builder needs Metadata.xml and treats Files.xml as optional")
{
    TestFolder folder("LaunchBoxBuilder");
    CHECK_FALSE(LaunchBoxIndexBuilder::HasData(folder.Path()));
    CHECK_FALSE(LaunchBoxIndexBuilder::Build(folder.Path(), nullptr).has_value());
    const std::shared_ptr<const LaunchBoxNameIndex> index = BuildFrom(folder.Path(), false);
    CHECK(LaunchBoxIndexBuilder::HasData(folder.Path()));
    CHECK(index->ArcadeFileCount() == 0);
    std::atomic<bool> cancel{true};
    const auto cancelled = LaunchBoxIndexBuilder::Build(folder.Path(), &cancel);
    REQUIRE_FALSE(cancelled.has_value());
}

TEST_CASE("The LaunchBox index store keeps the index until the files change")
{
    LaunchBoxIndexStore::Clear();
    TestFolder folder("LaunchBoxStore");
    TestImportProject::WriteText(folder.Path() / "Metadata.xml", MetadataXml);
    bool built = false;
    auto first = LaunchBoxIndexStore::Get(folder.Path(), nullptr, &built);
    REQUIRE(first.has_value());
    CHECK(built);
    auto second = LaunchBoxIndexStore::Get(folder.Path(), nullptr, &built);
    REQUIRE(second.has_value());
    CHECK_FALSE(built);
    CHECK(first->get() == second->get());
    // A file that changed in size is read again.
    TestImportProject::WriteText(folder.Path() / "Metadata.xml", std::string(MetadataXml) + "<!-- more -->\n");
    auto third = LaunchBoxIndexStore::Get(folder.Path(), nullptr, &built);
    REQUIRE(third.has_value());
    CHECK(built);
    CHECK(first->get() != third->get());
    LaunchBoxIndexStore::Clear();
}
