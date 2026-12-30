// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <memory>
#include <string>
#include <vector>

#include "GDDescription.h"
#include "GDDocument.h"
#include "GDSerializer.h"
#include "Data/Destinations/Destination.h"
#include "Data/Games/GamesConfig.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroSystems.h"
#include "Data/Destinations/Destinations.h"
#include "Data/Mix/MixData.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Games/MetaDataMapEntry.h"
#include "Data/Games/RetroFolderSource.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroImageSource.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Mix/MixImage.h"
#include "Data/Mix/MixImageFallback.h"
#include "Data/Mix/MixLayer.h"
#include "Data/Mix/ScraperStaticImageConfig.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameConfig.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperGameMediaConfig.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemConfig.h"
#include "Data/Scraper/ScraperSystemMediaConfig.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "GameLists/GameListValues.h"
#include "Import/Legacy/LegacyImportRunner.h"
#include "Import/Legacy/LegacyReportText.h"
#include "Import/Legacy/LegacyProjectConverter.h"
#include "Import/Legacy/LegacyTree.h"
#include "Support/TestFolder.h"
#include "Support/TestLegacyImport.h"
#include "Support/TestObjectCompare.h"

using namespace GenericData;
using namespace RetroManager;
using RetroManagerTests::TestFolder;
using RetroManagerTests::TestLegacyImport;

namespace
{

namespace fs = std::filesystem;

// The child of `parent` of class T and this name, or null.
template <class T>
T* ChildNamed(const GDItem& parent, std::string_view name)
{
    for (const auto& child : parent.Children())
    {
        if (auto* typed = dynamic_cast<T*>(child.get()); typed != nullptr && typed->Name() == name)
            return typed;
    }
    return nullptr;
}

template <class T>
std::vector<T*> ChildrenOf(const GDItem& parent)
{
    std::vector<T*> found;
    for (const auto& child : parent.Children())
    {
        if (auto* typed = dynamic_cast<T*>(child.get()))
            found.push_back(typed);
    }
    return found;
}

// An import of the example files that has finished and been loaded back.
struct Imported
{
    explicit Imported(bool withScraper, const char* folderName) : folder(folderName)
    {
        runner = std::make_unique<LegacyImportRunner>(TestLegacyImport::ExampleRequest(folder.Path(), withScraper), TestLegacyImport::Table());
        state = runner->RunAll();
        if (state == LegacyImportRunner::State::Done)
        {
            document = TestLegacyImport::Load(runner->ProjectFile());
            project = dynamic_cast<RetroProject*>(document->Root());
        }
    }

    GDItem& Container(std::string_view name) const
    {
        for (const auto& child : project->Children())
        {
            if (child->Name() == name || child->Name() == std::string(name) + " Data")
                return *child;
        }
        throw std::runtime_error("no container " + std::string(name));
    }

    TestFolder folder;
    std::unique_ptr<LegacyImportRunner> runner;
    LegacyImportRunner::State state = LegacyImportRunner::State::Running;
    std::unique_ptr<GDDocument> document;
    RetroProject* project = nullptr;
};

RetroSystem* System(const Imported& imported, std::string_view id)
{
    auto* games = LegacyTree::FindChild<GamesData>(*imported.project);
    auto* systems = LegacyTree::FindChild<RetroSystems>(*games);
    return ChildNamed<RetroSystem>(*systems, id);
}

ScraperData& Scraper(const Imported& imported)
{
    return *LegacyTree::FindChild<ScraperData>(*imported.project);
}

} // namespace

TEST_CASE("Legacy import: the example import finishes and the project loads")
{
    Imported imported(true, "RetroManagerTests_LegacyAll");
    REQUIRE(imported.state == LegacyImportRunner::State::Done);
    REQUIRE(imported.project != nullptr);
    CHECK(imported.project->GetProperty("ProjectName")->As<std::string>() == "Imported");
    CHECK(imported.project->GetProperty("ScrapeCacheRoot")->As<std::string>() == "D:/Example/cache");
    CHECK(fs::exists(imported.runner->ProjectFile()));
    CHECK_FALSE(fs::exists(LegacyImportRunner::StagingFolder(TestLegacyImport::ExampleRequest(imported.folder.Path(), true))));
    CHECK(imported.runner->Progress() == doctest::Approx(1.0));
}

TEST_CASE("Legacy import: sources keep their order, kind, flags and metadata map")
{
    Imported imported(true, "RetroManagerTests_LegacySources");
    REQUIRE(imported.state == LegacyImportRunner::State::Done);
    auto* games = LegacyTree::FindChild<GamesData>(*imported.project);
    auto* config = LegacyTree::FindChild<GamesConfig>(*games);
    REQUIRE(config->Children().size() == 2);

    const auto* image = dynamic_cast<const RetroImageSource*>(config->Children()[0].get());
    REQUIRE(image != nullptr);
    CHECK(image->Name() == "Example Image");
    CHECK(image->Filename() == "D:/Example/example.img");
    CHECK(image->UseInImport());
    CHECK_FALSE(image->UseForBios());
    CHECK(image->MetaDataMode() == MetaDataListMode::Include);

    const auto* folder = dynamic_cast<const RetroFolderSource*>(config->Children()[1].get());
    REQUIRE(folder != nullptr);
    CHECK(folder->Name() == "Example Share");
    CHECK(folder->FolderPath() == "D:/Example/share");
    CHECK(folder->UseForRoms());
    CHECK(folder->UseForMetaData());
    CHECK(folder->UseForBios());
    CHECK(folder->MediaSearchPattern() == "media/{system}/{rom}");
    CHECK(folder->MetaDataMode() == MetaDataListMode::Exclude);
    REQUIRE(folder->Children().size() == 1);
    const auto* entry = dynamic_cast<const MetaDataMapEntry*>(folder->Children()[0].get());
    REQUIRE(entry != nullptr);
    CHECK(entry->SrcTag() == "desc");
    CHECK(entry->DstTag() == "description");
}

TEST_CASE("Legacy import: systems and games are converted, an unknown system is reported and left out")
{
    Imported imported(true, "RetroManagerTests_LegacyGames");
    REQUIRE(imported.state == LegacyImportRunner::State::Done);
    auto* games = LegacyTree::FindChild<GamesData>(*imported.project);
    auto* systems = LegacyTree::FindChild<RetroSystems>(*games);
    CHECK(systems->Children().size() == 3);
    CHECK(ChildNamed<RetroSystem>(*systems, "xyzsystem") == nullptr);

    RetroSystem* snes = System(imported, "snes");
    REQUIRE(snes != nullptr);
    CHECK(snes->System() == "snes");
    CHECK(snes->IsIncluded());
    CHECK(snes->MaxGamesToKeep() == 10);
    REQUIRE(snes->Children().size() == 5);
    RetroSystem* nes = System(imported, "nes");
    REQUIRE(nes != nullptr);
    CHECK_FALSE(nes->IsIncluded());

    const auto* alpha = dynamic_cast<const RetroGame*>(snes->Children()[0].get());
    REQUIRE(alpha != nullptr);
    CHECK(alpha->Name() == "Alpha Quest");
    CHECK(alpha->RomPath() == "./Alpha Quest.sfc");
    CHECK(alpha->Description() == "A made-up adventure.");
    CHECK(alpha->Rating() == doctest::Approx(0.8f));
    CHECK(alpha->ReleaseDate() == GameListValues::NormalizeDate("19950312"));
    CHECK(alpha->ReleaseDate().size() == 15);
    CHECK(alpha->LastPlayed() == "20240102T030405");
    CHECK(alpha->Crc32() == "AABBCCDD");
    CHECK(alpha->ScreenScraperId() == 1111);
    CHECK(alpha->IsFavorite());
    CHECK(alpha->IsKidGame());
    CHECK(alpha->PlayCount() == 3);
    CHECK(alpha->MakeFavorite());
    CHECK(alpha->OurRanking() == 4);
    CHECK(alpha->IsIncluded());
    // A relative path without ./ gets it; ./, ../ and absolute paths stay.
    CHECK(alpha->GetProperty("ImagePath")->As<std::string>() == "./media/Alpha Quest-image.png");
    CHECK(alpha->GetProperty("ThumbnailPath")->As<std::string>() == "./media/Alpha Quest-thumb.png");
    CHECK(alpha->GetProperty("MarqueePath")->As<std::string>() == "D:/Example/marquees/alpha.png");
    CHECK(alpha->GetProperty("VideoPath")->As<std::string>() == "../video/alpha.mp4");
    CHECK(alpha->GetProperty("ManualPath")->As<std::string>() == "./manuals/alpha.pdf");
    REQUIRE(alpha->CustomMediaPaths().size() == 1);
    CHECK(alpha->CustomMediaPaths()[0].first == "extra");

    auto* games0 = LegacyTree::FindChild<GamesData>(*imported.project);
    auto* config = LegacyTree::FindChild<GamesConfig>(*games0);
    const UniqueId shareId = config->Children()[1]->Id();
    CHECK(alpha->SourceForRomRef().id == shareId);

    const auto* delta = dynamic_cast<const RetroGame*>(snes->Children()[4].get());
    REQUIRE(delta != nullptr);
    CHECK(delta->Name() == "Delta Puzzle");
    CHECK_FALSE(delta->IsIncluded());
    CHECK(delta->SourceForRomRef().id.IsNull());

    RetroSystem* mega = System(imported, "megadrive");
    REQUIRE(mega != nullptr);
    REQUIRE(mega->Children().size() == 2);
    // A date nobody can read is kept as written.
    CHECK(dynamic_cast<const RetroGame*>(mega->Children()[0].get())->ReleaseDate() == "not a date");

    // Two games with one ROM path are both kept.
    const auto* beta = dynamic_cast<const RetroGame*>(snes->Children()[1].get());
    const auto* copy = dynamic_cast<const RetroGame*>(snes->Children()[2].get());
    CHECK(beta->RomPath() == copy->RomPath());
}

TEST_CASE("Legacy import: the folders become destinations")
{
    Imported imported(true, "RetroManagerTests_LegacyDestinations");
    REQUIRE(imported.state == LegacyImportRunner::State::Done);
    auto* destinations = LegacyTree::FindChild<Destinations>(*imported.project);
    REQUIRE(destinations->Children().size() == 2);
    const auto* output = ChildNamed<Destination>(*destinations, "Legacy scraper output");
    const auto* target = ChildNamed<Destination>(*destinations, "Legacy target roms");
    REQUIRE(output != nullptr);
    REQUIRE(target != nullptr);
    CHECK(output->RootPath() == "D:/Example/output");
    CHECK(target->RootPath() == "D:/Example/target");
    CHECK(output->Kind() == DestinationKind::LocalFolder);
    bool isRoms = false;
    CHECK(LegacyProjectConverter::DestinationRoot("D:/Example/other", isRoms) == "D:/Example/other");
    CHECK_FALSE(isRoms);
    CHECK(LegacyProjectConverter::DestinationRoot("D:\\Example\\share\\ROMS\\", isRoms) == "D:\\Example\\share");
    CHECK(isRoms);
}

TEST_CASE("Legacy import: the scraper configuration is converted")
{
    Imported imported(true, "RetroManagerTests_LegacyConfig");
    REQUIRE(imported.state == LegacyImportRunner::State::Done);
    auto* config = LegacyTree::FindChild<ScraperConfig>(Scraper(imported));
    REQUIRE(config != nullptr);
    CHECK(config->PixelcadeMarqueesPath() == "D:/Example/pixelcade");
    CHECK(config->RegionPriority().size() == 3);
    CHECK(config->ScreenScraperCacheRefreshDays() == 14);

    const auto* systemConfig = ChildNamed<ScraperSystemConfig>(*config, "Console Systems");
    REQUIRE(systemConfig != nullptr);
    CHECK(systemConfig->SpecificSystems() == std::vector<std::string>{"snes", "megadrive"});
    const auto* gameConfig = ChildNamed<ScraperGameConfig>(*systemConfig, "Games");
    REQUIRE(gameConfig != nullptr);
    // The shader slot is not carried: the box slot, the marquee slot and the mix configuration are.
    CHECK(gameConfig->Children().size() == 3);
    const auto* box = ChildNamed<ScraperGameMediaConfig>(*gameConfig, "Box Front");
    REQUIRE(box != nullptr);
    CHECK(box->MediaType() == GameImageMediaType::BoxFront);
    CHECK(box->OutputTag() == "boxart");
    CHECK(box->PreferredDimensions().x == doctest::Approx(300.0f));
    CHECK(box->DimensionTolerance() == doctest::Approx(1.5));
    REQUIRE(box->Children().size() == 1);
    CHECK(ChildNamed<ScraperSystemMediaConfig>(*systemConfig, "System Logo") != nullptr);
}

TEST_CASE("Legacy import: mixes keep their layers, components and references")
{
    Imported imported(true, "RetroManagerTests_LegacyMixes");
    REQUIRE(imported.state == LegacyImportRunner::State::Done);
    auto* mixData = LegacyTree::FindChild<MixData>(Scraper(imported));
    REQUIRE(mixData != nullptr);
    const auto* mix = ChildNamed<MixImage>(*mixData, "Marquee Mix");
    REQUIRE(mix != nullptr);
    CHECK(mix->CanvasPixelSize().x == doctest::Approx(1280.0f));
    CHECK(ChildNamed<ScraperStaticImageConfig>(*mixData, "Frame") != nullptr);

    auto* config = LegacyTree::FindChild<ScraperConfig>(Scraper(imported));
    const auto* systemConfig = ChildNamed<ScraperSystemConfig>(*config, "Console Systems");
    const auto* gameConfig = ChildNamed<ScraperGameConfig>(*systemConfig, "Games");
    const auto* box = ChildNamed<ScraperGameMediaConfig>(*gameConfig, "Box Front");
    const auto* mixConfig = ChildNamed<ScraperGameMixConfig>(*gameConfig, "Marquee Mix");
    REQUIRE(mixConfig != nullptr);
    CHECK(mixConfig->OutputTag() == "marquee-mix");
    CHECK(mixConfig->MixRef().id == mix->Id());

    const auto* layer = ChildNamed<MixLayer>(*mix, "Box");
    REQUIRE(layer != nullptr);
    CHECK(layer->MediaConfigRef().id == box->Id());
    REQUIRE(layer->Transform() != nullptr);
    CHECK(layer->Transform()->Pos().x == doctest::Approx(10.0f));
    CHECK(layer->Transform()->Pos().y == doctest::Approx(20.0f));
    CHECK(layer->Transform()->Rotation() == doctest::Approx(15.0f));
    CHECK(layer->Transform()->Scale().x == doctest::Approx(1.5f));
    REQUIRE(layer->Display() != nullptr);
    CHECK(layer->Display()->Opacity() == doctest::Approx(0.75f));
    CHECK(layer->Display()->ZIndex() == doctest::Approx(2.0f));
    CHECK(layer->Children().size() == 3);

    // A layer whose target is not in the file has no reference, and the report says so.
    const auto* gone = ChildNamed<MixLayer>(*mix, "Gone Target");
    REQUIRE(gone != nullptr);
    CHECK(gone->MediaConfigRef().id.IsNull());
    CHECK(imported.runner->Report().FindProblem("MixLayer.MediaConfig", "its media configuration is not in the new project") != nullptr);

    const auto* fallback = ChildNamed<MixImageFallback>(*mix, "Fallback Canvas");
    REQUIRE(fallback != nullptr);
    CHECK(fallback->CanvasPixelSize().x == doctest::Approx(640.0f));
    CHECK(fallback->Children().size() == 1);
}

TEST_CASE("Legacy import: scraper games are matched to games by ROM path")
{
    Imported imported(true, "RetroManagerTests_LegacyScraped");
    REQUIRE(imported.state == LegacyImportRunner::State::Done);
    auto* scraped = LegacyTree::FindChild<ScrapedData>(Scraper(imported));
    REQUIRE(scraped != nullptr);
    // gba has no RetroSystem and "weird" is no platform: only snes is kept.
    REQUIRE(scraped->Children().size() == 1);
    const auto* snes = dynamic_cast<const ScraperSystem*>(scraped->Children()[0].get());
    REQUIRE(snes != nullptr);
    CHECK(snes->SystemRef().id == System(imported, "snes")->Id());
    CHECK(ChildrenOf<ScraperSystemMedia>(*snes).size() == 1);
    const auto scraperGames = ChildrenOf<ScraperGame>(*snes);
    REQUIRE(scraperGames.size() == 3);

    RetroSystem* gameSnes = System(imported, "snes");
    const UniqueId alphaId = gameSnes->Children()[0]->Id();
    const UniqueId betaId = gameSnes->Children()[1]->Id();
    const UniqueId gammaId = gameSnes->Children()[3]->Id();

    const ScraperGame* alpha = scraperGames[0];
    CHECK(alpha->GameRef().id == alphaId);
    CHECK(alpha->CacheName() == "Alpha Quest");
    CHECK(alpha->ScreenScraperGameId() == "1111");
    const auto alphaMedia = ChildrenOf<ScraperGameMedia>(*alpha);
    REQUIRE(alphaMedia.size() == 2);
    CHECK(alphaMedia[0]->MediaType() == GameImageMediaType::BoxFront);
    CHECK(alphaMedia[0]->Locked());
    CHECK(alphaMedia[0]->HasAlternatives());
    CHECK(alphaMedia[0]->FileSize() == 4096);
    CHECK(alphaMedia[0]->SourceUrl() == "https://example.invalid/a.png");
    CHECK(alphaMedia[0]->Region() == "us");
    CHECK(alphaMedia[0]->Source() == MediaSource::ScreenScraper);
    auto* gameConfig = ChildNamed<ScraperGameConfig>(*ChildNamed<ScraperSystemConfig>(*LegacyTree::FindChild<ScraperConfig>(Scraper(imported)), "Console Systems"), "Games");
    CHECK(alphaMedia[0]->ConfigRefRef().id == ChildNamed<ScraperGameMediaConfig>(*gameConfig, "Box Front")->Id());
    CHECK(alphaMedia[1]->Source() == MediaSource::Local);
    CHECK(alphaMedia[1]->StorageLocation() == "D:/Example/local/alpha-marquee.png");
    CHECK(alphaMedia[1]->ConfigRefRef().id.IsNull());

    // Backslashes and the leading ./ do not matter; the first of two games with one ROM path is the match.
    CHECK(scraperGames[1]->GameRef().id == betaId);
    // A difference of letter case only is matched too, and counted.
    CHECK(scraperGames[2]->GameRef().id == gammaId);
    CHECK(imported.runner->Report().FindProblem("RetroScraperGame.RomPath", "matched to the game whose ROM path differs only in letter case") != nullptr);

    // The scraper game's hash fills the empty one of the game.
    CHECK(dynamic_cast<const RetroGame*>(gameSnes->Children()[1].get())->Crc32() == "11223344");
}

TEST_CASE("Legacy import: the report counts what was converted and skipped, by kind and reason")
{
    Imported imported(true, "RetroManagerTests_LegacyReport");
    REQUIRE(imported.state == LegacyImportRunner::State::Done);
    const LegacyReport& report = imported.runner->Report();
    CHECK(report.Counts("BatoceraSystem").read == 4);
    CHECK(report.Counts("BatoceraSystem").converted == 3);
    CHECK(report.Counts("BatoceraSystem").skipped == 1);
    CHECK(report.Counts("BatoceraGame").read == 10);
    CHECK(report.Counts("BatoceraGame").converted == 8);
    CHECK(report.Counts("BatoceraGame").skipped == 2);
    CHECK(report.Counts("RetroScraperGame").read == 5);
    CHECK(report.Counts("RetroScraperGame").converted == 3);
    CHECK(report.Counts("RetroScraperGame").skipped == 2);
    CHECK(report.Counts("RetroScraperGameMedia").converted == 3);
    CHECK(report.Counts("RetroScraperGameMedia").skipped == 1);
    CHECK(report.Counts("ShaderProcessedGameImageConfig").skipped == 1);
    CHECK(report.Counts("ShaderEffectImageOp").skipped == 1);

    const auto* unknown = report.FindProblem("BatoceraSystem", "the system table has no such system");
    REQUIRE(unknown != nullptr);
    CHECK(unknown->count == 1);
    REQUIRE(unknown->examples.size() == 1);
    CHECK(unknown->examples[0] == "xyzsystem (2 games)");
    const auto* noGame = report.FindProblem("RetroScraperGame", "no game of the system has the same ROM path");
    REQUIRE(noGame != nullptr);
    CHECK(noGame->examples[0] == "snes: ./No Such Game.sfc");
    CHECK(report.FindProblem("BatoceraGame.RomPath", "another game of the system has the same ROM path; scraper games match the first") != nullptr);
    CHECK(report.FindProblem("RetroScraperSystemConfig.SpecificSystems", "the platform is not in the system table") != nullptr);
    CHECK(report.FindProblem("RetroScraperGame.ProcessedImageTags", "shader processing is not ported") != nullptr);
}

TEST_CASE("Legacy import: the report text has a summary, counts, reasons with examples and notes")
{
    Imported imported(true, "RetroManagerTests_LegacyText");
    REQUIRE(imported.state == LegacyImportRunner::State::Done);
    const LegacyReport& report = imported.runner->Report();
    CHECK(LegacyReportText::Summary(report) == "3 systems, 8 games, 3 scraper games, 4 media records, 10 skipped");

    const std::vector<std::string> lines = LegacyReportText::Format(report);
    REQUIRE_FALSE(lines.empty());
    CHECK(lines[0] == "Import Legacy Project: done, " + LegacyReportText::Summary(report));
    bool counts = false;
    bool skipped = false;
    bool note = false;
    for (const std::string& line : lines)
    {
        counts = counts || line == "  BatoceraGame: read 10, converted 8, skipped 2";
        skipped = skipped || line == "  skipped: BatoceraSystem: the system table has no such system (1), first: xyzsystem (2 games)";
        note = note || line.starts_with("  note: Check the scrape cache folder");
    }
    CHECK(counts);
    CHECK(skipped);
    CHECK(note);
}

TEST_CASE("Legacy import: a game project alone imports its games and nothing of the scraper")
{
    Imported imported(false, "RetroManagerTests_LegacyGamesOnly");
    REQUIRE(imported.state == LegacyImportRunner::State::Done);
    CHECK(System(imported, "snes")->Children().size() == 5);
    CHECK(imported.project->GetProperty("ScrapeCacheRoot")->As<std::string>().empty());
    CHECK(LegacyTree::FindChild<ScrapedData>(Scraper(imported))->Children().empty());
    CHECK(LegacyTree::FindChild<ScraperConfig>(Scraper(imported))->Children().empty());
    auto* destinations = LegacyTree::FindChild<Destinations>(*imported.project);
    REQUIRE(destinations->Children().size() == 1);
    CHECK(dynamic_cast<const Destination*>(destinations->Children()[0].get())->RootPath() == "D:/Example/target");
    CHECK(imported.runner->Report().Counts("RetroScraperGame").read == 0);
}

TEST_CASE("Legacy import: the imported project saves and loads to the same objects")
{
    Imported imported(true, "RetroManagerTests_LegacyRoundTrip");
    REQUIRE(imported.state == LegacyImportRunner::State::Done);
    TestFolder second("RetroManagerTests_LegacyRoundTrip2");
    imported.document->SetPath(second.Path() / "Again.rmproj");
    REQUIRE(GDSerializer(GDDescription::Instance()).Save(*imported.document).has_value());
    const auto again = TestLegacyImport::Load(second.Path() / "Again.rmproj");
    const auto report = RetroManagerTests::TestObjectCompare::Compare(*imported.project, *again->Root());
    // The project name is in the file name as well, so only the object trees are compared.
    CHECK(report.firstDifference.empty());
    CHECK(report.objects > 40);
}

TEST_CASE("Legacy import: Validate refuses what cannot be imported")
{
    TestFolder folder("RetroManagerTests_LegacyValidate");
    const LegacyImportRequest good = TestLegacyImport::ExampleRequest(folder.Path(), true);
    CHECK(LegacyImportRunner::Validate(good).has_value());

    LegacyImportRequest request = good;
    request.batoceraFile = folder.Path() / "Nothing.batoceraproj";
    CHECK_FALSE(LegacyImportRunner::Validate(request).has_value());
    request = good;
    request.batoceraFile = TestLegacyImport::DataFile("Example.scraperproj");
    CHECK_FALSE(LegacyImportRunner::Validate(request).has_value());
    request = good;
    request.scraperFile = TestLegacyImport::DataFile("Example.batoceraproj");
    CHECK_FALSE(LegacyImportRunner::Validate(request).has_value());
    request = good;
    request.projectName = "bad/name";
    CHECK_FALSE(LegacyImportRunner::Validate(request).has_value());
    request.projectName = "";
    CHECK_FALSE(LegacyImportRunner::Validate(request).has_value());
    request = good;
    request.projectFolder = TestLegacyImport::DataFile("");
    const auto oldFolder = LegacyImportRunner::Validate(request);
    REQUIRE_FALSE(oldFolder.has_value());
    CHECK(oldFolder.error().ToString().find("folder of the old project files") != std::string::npos);

    request = good;
    fs::create_directories(request.projectFolder);
    CHECK(LegacyImportRunner::Validate(request).has_value());
    { std::ofstream(request.projectFolder / "Other.rmproj") << "{}"; }
    const auto holds = LegacyImportRunner::Validate(request);
    REQUIRE_FALSE(holds.has_value());
    CHECK(holds.error().ToString().find("already holds a project") != std::string::npos);
    fs::remove(request.projectFolder / "Other.rmproj");
    { std::ofstream(request.projectFolder / "notes.txt") << "x"; }
    CHECK_FALSE(LegacyImportRunner::Validate(request).has_value());
}

TEST_CASE("Legacy import: cancel and failure leave no folder behind, the old files untouched")
{
    TestFolder folder("RetroManagerTests_LegacyCancel");
    const LegacyImportRequest request = TestLegacyImport::ExampleRequest(folder.Path(), true);
    const auto before = fs::last_write_time(request.batoceraFile);

    LegacyImportRunner runner(request, TestLegacyImport::Table());
    for (int i = 0; i < 4; ++i)
        REQUIRE(runner.Step() == LegacyImportRunner::State::Running);
    runner.Cancel();
    CHECK(runner.Step() == LegacyImportRunner::State::Cancelled);
    CHECK_FALSE(fs::exists(request.projectFolder));
    CHECK_FALSE(fs::exists(LegacyImportRunner::StagingFolder(request)));
    CHECK(fs::last_write_time(request.batoceraFile) == before);

    // Cancel right before the save: still nothing on disk.
    LegacyImportRunner late(request, TestLegacyImport::Table());
    while (late.Progress() < 0.85 && late.GetState() == LegacyImportRunner::State::Running)
        late.Step();
    late.Cancel();
    CHECK(late.RunAll() == LegacyImportRunner::State::Cancelled);
    CHECK_FALSE(fs::exists(request.projectFolder));
    CHECK_FALSE(fs::exists(LegacyImportRunner::StagingFolder(request)));

    // A wrong kind of file fails with the reason and also leaves nothing.
    LegacyImportRequest wrong = request;
    wrong.scraperFile = TestLegacyImport::DataFile("Example.batoceraproj");
    LegacyImportRunner failing(wrong, TestLegacyImport::Table());
    CHECK(failing.RunAll() == LegacyImportRunner::State::Failed);
    REQUIRE(failing.Failure().has_value());
    CHECK_FALSE(fs::exists(request.projectFolder));
    CHECK_FALSE(fs::exists(LegacyImportRunner::StagingFolder(request)));
}
