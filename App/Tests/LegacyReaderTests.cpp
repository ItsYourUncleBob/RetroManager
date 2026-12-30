// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>

#include "Import/Legacy/LegacyBatoceraReader.h"
#include "Import/Legacy/LegacyReport.h"
#include "Import/Legacy/LegacyScraperReader.h"
#include "Support/TestLegacyImport.h"

using namespace RetroManager;
using RetroManagerTests::TestLegacyImport;

TEST_CASE("Legacy reader: the example game project is read with its counts")
{
    LegacyReport report;
    const auto project = LegacyBatoceraReader::Read(TestLegacyImport::DataFile("Example.batoceraproj"), report);
    REQUIRE(project.has_value());
    CHECK(project->projectName == "Example Collection");
    CHECK(project->pixelcadeMarqueesSourcePath == "D:/Example/pixelcade");
    CHECK(project->targetRomsPath == "D:/Example/target/roms");
    CHECK(project->sources.size() == 2);
    CHECK(project->platforms == 2);
    REQUIRE(project->systems.size() == 4);
    CHECK(project->systems[0].name == "snes");
    CHECK(project->systems[0].games.size() == 5);
    CHECK(project->systems[0].maxGamesToKeep == 10);
    CHECK(project->systems[3].name == "xyzsystem");

    CHECK(report.Counts("BatoceraSystem").read == 4);
    CHECK(report.Counts("BatoceraGame").read == 10);
    CHECK(report.Counts("BatoceraImageRef").read == 1);
    CHECK(report.Counts("BatoceraShareRef").read == 1);
    CHECK(report.Counts("BatoceraPlatform").read == 2);
}

TEST_CASE("Legacy reader: a game keeps every value, the other games take the old defaults")
{
    LegacyReport report;
    const auto project = LegacyBatoceraReader::Read(TestLegacyImport::DataFile("Example.batoceraproj"), report);
    REQUIRE(project.has_value());
    const LegacySystem& snes = project->systems[0];

    const LegacyGame& alpha = snes.games[0];
    CHECK(alpha.values.name == "Alpha Quest");
    CHECK(alpha.values.romPath == "./Alpha Quest.sfc");
    CHECK(alpha.values.description == "A made-up adventure.");
    CHECK(alpha.values.rating == doctest::Approx(0.8f));
    CHECK(alpha.values.releaseDate == "19950312");
    CHECK(alpha.values.genreId == 2);
    CHECK(alpha.values.screenScraperId == 1111);
    CHECK(alpha.values.crc32 == "AABBCCDD");
    CHECK(alpha.values.isFavorite);
    CHECK(alpha.values.isKidGame);
    CHECK(alpha.values.playCount == 3);
    CHECK(alpha.makeFavorite);
    CHECK_FALSE(alpha.makeKidGame);
    CHECK(alpha.ourRanking == 4);
    CHECK(alpha.isIncluded);
    CHECK(alpha.values.media[0] == "media/Alpha Quest-image.png");
    CHECK(alpha.values.customMedia.size() == 1);
    CHECK(alpha.romSourceId != 0);
    CHECK(alpha.mediaSourceIds[0] == alpha.romSourceId);

    // The old defaults: not included, no ranking, no name of its own (the item name is used).
    const LegacyGame& delta = snes.games[4];
    CHECK(delta.itemName == "Delta Puzzle");
    CHECK(delta.values.name == "Delta Puzzle");
    CHECK_FALSE(delta.isIncluded);
    CHECK(delta.ourRanking == -1);
    CHECK(delta.values.romPath.empty());
    CHECK(delta.romSourceId == 0);
}

TEST_CASE("Legacy reader: an unknown property is counted, not fatal")
{
    LegacyReport report;
    REQUIRE(LegacyBatoceraReader::Read(TestLegacyImport::DataFile("Example.batoceraproj"), report).has_value());
    CHECK(report.UnknownProperties().at("BatoceraGame.UnknownGameProperty") == 1);
    CHECK(report.UnknownProperties().at("BatoceraProject.FutureProjectOption") == 1);
}

TEST_CASE("Legacy reader: booleans, ids and numbers are read in every form the old loader accepted")
{
    const std::string text = R"({"$type":"BatoceraProject","objectName":"Old","Children":[
        {"$type":"BatoceraSystem","objectName":"snes","IsIncluded":true,"MaxGamesToKeep":"7","UniqueId":"12","Children":[
            {"$type":"BatoceraGame","objectName":"One","IsIncluded":"1","Rating":"0.5","RomPath":"./One.sfc","SourceImageForRom":"0x0000000000000010"},
            {"$type":"BatoceraGame","GDEName":"Two","IsIncluded":"no","PlayCount":4}]}]})";
    LegacyReport report;
    const auto project = LegacyBatoceraReader::ReadText(text, "inline.batoceraproj", report);
    REQUIRE(project.has_value());
    REQUIRE(project->systems.size() == 1);
    const LegacySystem& system = project->systems[0];
    CHECK(system.name == "snes");
    CHECK(system.isIncluded);
    CHECK(system.maxGamesToKeep == 7);
    REQUIRE(system.games.size() == 2);
    CHECK(system.games[0].itemName == "One");
    CHECK(system.games[0].isIncluded);
    CHECK(system.games[0].values.rating == doctest::Approx(0.5f));
    CHECK(system.games[0].romSourceId == 16);
    CHECK_FALSE(system.games[1].isIncluded);
    CHECK(system.games[1].values.playCount == 4);
}

TEST_CASE("Legacy reader: a system found inside another is flattened after it")
{
    const std::string text = R"({"$type":"BatoceraProject","GDEName":"P","Children":[
        {"$type":"BatoceraSystem","GDEName":"c64","Children":[
            {"$type":"BatoceraGame","GDEName":"A","RomPath":"a.d64"},
            {"$type":"BatoceraSystem","GDEName":"c64","Children":[{"$type":"BatoceraGame","GDEName":"B","RomPath":"b.d64"}]}]}]})";
    LegacyReport report;
    const auto project = LegacyBatoceraReader::ReadText(text, "inline.batoceraproj", report);
    REQUIRE(project.has_value());
    REQUIRE(project->systems.size() == 2);
    CHECK_FALSE(project->systems[0].wasNested);
    CHECK(project->systems[1].wasNested);
    CHECK(project->systems[1].games.size() == 1);
}

TEST_CASE("Legacy reader: a file of the wrong kind or broken JSON is a clear error")
{
    LegacyReport report;
    const auto wrong = LegacyBatoceraReader::Read(TestLegacyImport::DataFile("Example.scraperproj"), report);
    REQUIRE_FALSE(wrong.has_value());
    CHECK(wrong.error().ToString().find("RetroScraperProject") != std::string::npos);
    CHECK(wrong.error().ToString().find("BatoceraManager project") != std::string::npos);

    const auto wrongScraper = LegacyScraperReader::Read(TestLegacyImport::DataFile("Example.batoceraproj"), report);
    REQUIRE_FALSE(wrongScraper.has_value());
    CHECK(wrongScraper.error().ToString().find("BatoceraProject") != std::string::npos);

    const auto broken = LegacyBatoceraReader::Read(TestLegacyImport::DataFile("Broken.batoceraproj"), report);
    REQUIRE_FALSE(broken.has_value());
    CHECK(broken.error().ToString().find("not JSON") != std::string::npos);

    CHECK_FALSE(LegacyBatoceraReader::Read(TestLegacyImport::DataFile("Missing.batoceraproj"), report).has_value());
    CHECK_FALSE(LegacyBatoceraReader::ReadText("[1, 2]", "array.batoceraproj", report).has_value());
    CHECK_FALSE(LegacyBatoceraReader::ReadText(R"({"GDEName": "no class"})", "noclass.batoceraproj", report).has_value());
}

TEST_CASE("Legacy reader: the example scraper project is read")
{
    LegacyReport report;
    const auto project = LegacyScraperReader::Read(TestLegacyImport::DataFile("Example.scraperproj"), report);
    REQUIRE(project.has_value());
    CHECK(project->imageCacheRoot == "D:/Example/cache");
    CHECK(project->outputGameLocationRoot == "D:/Example/output/roms");
    CHECK(project->referenceGameLocationRoot == "D:/Example/reference");
    CHECK(project->configs.size() == 1);
    CHECK(project->mixes.size() == 1);
    REQUIRE(project->systems.size() == 3);

    const LegacyScrapedSystem& snes = project->systems[0];
    CHECK(snes.platformNumber == 21);
    REQUIRE(snes.games.size() == 4);
    CHECK(snes.systemMedia.size() == 1);
    const LegacyScrapedGame& alpha = snes.games[0];
    CHECK(alpha.romPath == "./Alpha Quest.sfc");
    CHECK(alpha.gameName == "Alpha Quest");
    CHECK(alpha.screenScraperGameId == "1111");
    CHECK(alpha.hadProcessedTags);
    REQUIRE(alpha.media.size() == 2);
    CHECK(alpha.media[0].locked);
    CHECK(alpha.media[0].hasAlternatives);
    CHECK(alpha.media[0].fileSize == 4096);
    CHECK(alpha.media[0].configRef != 0);
    CHECK(alpha.media[1].configRef == 424242);
    CHECK_FALSE(project->systems[2].platformNumber.has_value());

    CHECK(report.Counts("RetroScraperGame").read == 5);
    CHECK(report.Counts("RetroScraperGameMedia").read == 4);
    CHECK(report.UnknownProperties().at("RetroScraperProject.FutureScraperOption") == 1);
}

TEST_CASE("Legacy reader: the older name of the cache folder is used when the new one is missing")
{
    const std::string text = R"({"$type":"RetroScraperProject","DownloadedImageCacheRoot":"D:/Example/old-cache","Children":[]})";
    LegacyReport report;
    const auto project = LegacyScraperReader::ReadText(text, "inline.scraperproj", report);
    REQUIRE(project.has_value());
    CHECK(project->imageCacheRoot == "D:/Example/old-cache");
}

TEST_CASE("Legacy reader: enums are read by name, with or without the k, in any case, or by number")
{
    const std::string text = R"({"$type":"RetroScraperProject","Children":[{"$type":"ScrapedData","Children":[
        {"$type":"RetroScraperSystem","System":"snes","Children":[{"$type":"RetroScraperGame","RomPath":"a","GameName":"A","Children":[
            {"$type":"RetroScraperGameMedia","MediaType":"BoxBack","Source":"kLocal"},
            {"$type":"RetroScraperGameMedia","MediaType":"kmarquee","Source":3},
            {"$type":"RetroScraperGameMedia","MediaType":"NotAType"},
            {"$type":"RetroScraperGameMedia"}]}]}]}]})";
    LegacyReport report;
    const auto project = LegacyScraperReader::ReadText(text, "inline.scraperproj", report);
    REQUIRE(project.has_value());
    const auto& media = project->systems[0].games[0].media;
    REQUIRE(media.size() == 4);
    CHECK(media[0].mediaTypeValid);
    CHECK(media[0].source == 3);
    CHECK(media[1].mediaTypeValid);
    CHECK(media[1].source == 3);
    CHECK(media[0].mediaType != media[1].mediaType);
    CHECK_FALSE(media[2].mediaTypeValid);
    // No type written: the old default, a BoxFront.
    CHECK(media[3].mediaTypeValid);
}
