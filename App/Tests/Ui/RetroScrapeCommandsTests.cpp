// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include "Application/GDEWindow.h"
#include "Commands/GDECommandRegistry.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Dialogs/GDEMessageDialog.h"
#include "EnumTypeHandler.h"
#include "GDSetPropertyCommand.h"
#include "Dialogs/GDEProgressDialog.h"
#include "GDFakeHttpClient.h"
#include "Menus/GDEMenuModel.h"
#include "Rendering/GDEDrawListRecorder.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Scraper/LaunchBox/LaunchBoxFiles.h"
#include "Scraper/Scrape/ScrapeLogText.h"
#include "Support/TestLaunchBoxData.h"
#include "Support/TestLogCapture.h"
#include "Tree/GDEProjectTree.h"
#include "UiScrapeFixture.h"
#include "Views/RetroScreenScraperAccountDialog.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDETextField.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

namespace
{

constexpr std::string_view AllIds[] = {RetroScrapeCommands::ScrapeProjectId,      RetroScrapeCommands::ScrapeSystemId,           RetroScrapeCommands::ScrapeGameId,
                                       RetroScrapeCommands::ScrapeSystemImagesId, RetroScrapeCommands::FillScreenScraperCacheId, RetroScrapeCommands::DownloadLaunchBoxDataId,
                                       RetroScrapeCommands::ScreenScraperAccountId,       RetroScrapeCommands::BulkClassifyId,           RetroScrapeCommands::ReevaluateBestMatchesId,
                                       RetroScrapeCommands::VerifyMediaCacheId,           RetroScrapeCommands::UpdateScreenScraperCacheId};
// The commands that need a project with a scrape cache folder (all but the account dialog).
constexpr std::string_view ProjectIds[] = {AllIds[0], AllIds[1], AllIds[2], AllIds[3], AllIds[4], AllIds[5], AllIds[7], AllIds[8], AllIds[9], AllIds[10]};

std::string ReadText(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return "<missing>";
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

bool Enabled(UiScrapeFixture& f, std::string_view id)
{
    const GDECommand* command = f.ui.editor->Application().Commands().Find(std::string(id));
    REQUIRE_MESSAGE(command != nullptr, "no command " << id);
    return command->IsEnabled();
}

// Two included games, one that is not included, one slot (the box) that both sources can fill.
void OneSlotProject(UiScrapeFixture& f)
{
    f.data.AddGame("Mystic Quest");
    f.data.AddGame("Zeta Quest");
    f.data.AddGame("Excluded Quest", nullptr, false);
    f.data.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
}

std::size_t GameMediaOf(UiScrapeFixture& f)
{
    return f.CountNodes<ScraperGameMedia>();
}

bool Has(const std::vector<std::string>& list, std::string_view id)
{
    return std::find(list.begin(), list.end(), std::string(id)) != list.end();
}

} // namespace

TEST_SUITE("RetroScrapeCommands")
{
    TEST_CASE("the commands are registered without chords, in the Scrape submenu and in the context menus of the tree")
    {
        UiScrapeFixture f("UiScrapeMenus");
        OneSlotProject(f);
        f.Open();
        const std::pair<std::string_view, const char*> expected[] = {{RetroScrapeCommands::ScrapeProjectId, "Scrape Project"},
                                                                     {RetroScrapeCommands::ScrapeSystemId, "Scrape System"},
                                                                     {RetroScrapeCommands::ScrapeGameId, "Scrape Game"},
                                                                     {RetroScrapeCommands::ScrapeSystemImagesId, "Scrape System Images"},
                                                                     {RetroScrapeCommands::FillScreenScraperCacheId, "Fill ScreenScraper Cache"},
                                                                     {RetroScrapeCommands::DownloadLaunchBoxDataId, "Download LaunchBox Data"},
                                                                     {RetroScrapeCommands::ScreenScraperAccountId, "ScreenScraper Account..."},
                                                                     {RetroScrapeCommands::BulkClassifyId, "Bulk Classify..."},
                                                                     {RetroScrapeCommands::ReevaluateBestMatchesId, "Re-evaluate Best Matches"},
                                                                     {RetroScrapeCommands::VerifyMediaCacheId, "Verify Media Cache"},
                                                                     {RetroScrapeCommands::UpdateScreenScraperCacheId, "Update ScreenScraper Cache"}};
        for (const auto& [id, label] : expected)
        {
            const GDECommand* command = f.ui.editor->Application().Commands().Find(std::string(id));
            REQUIRE_MESSAGE(command != nullptr, "no command " << id);
            CHECK(command->Label() == label);
            CHECK(command->DefaultChord().empty());
            CHECK_FALSE(command->Description().empty());
        }
        GDEMenuModel model;
        f.extensions->BuildMenu("Collection", model);
        const GDEMenuItem* submenu = nullptr;
        for (const GDEMenuItem& item : model.Items())
            if (item.kind == GDEMenuItem::Kind::Submenu && item.label == RetroScrapeCommands::MenuTitle)
                submenu = &item;
        REQUIRE(submenu != nullptr);
        std::vector<std::string> ids;
        for (const GDEMenuItem& item : submenu->children)
            if (item.kind == GDEMenuItem::Kind::Command)
                ids.push_back(item.commandId);
        CHECK(ids == std::vector<std::string>{"Retro.ScrapeProject", "Retro.ScrapeSystem", "Retro.ScrapeGame", "Retro.ScrapeSystemImages", "Retro.ScrapeMetadataProject", "Retro.ScrapeMetadataSystem", "Retro.ScrapeMetadataGame", "Retro.ForgetUserEdits",
                                              "Retro.FillScreenScraperCache",
                                              "Retro.DownloadLaunchBoxData", "Retro.BulkClassify", "Retro.ReviewPixelcadeMatches", "Retro.ReevaluateBestMatches", "Retro.VerifyMediaCache",
                                              "Retro.UpdateScreenScraperCache", "Retro.ScreenScraperAccount"});

        const auto contextIds = [&](std::string_view path) {
            f.ui.Select(path);
            GDEMenuModel context;
            f.ui.editor->ProjectTree()->BuildMenu("ProjectTreeContext", context);
            std::vector<std::string> result;
            for (const GDEMenuItem& item : context.Items())
                result.push_back(item.commandId);
            return result;
        };
        const std::vector<std::string> onSystem = contextIds("Games/Systems/snes");
        CHECK(Has(onSystem, RetroScrapeCommands::ScrapeSystemId));
        CHECK(Has(onSystem, RetroScrapeCommands::ScrapeSystemImagesId));
        CHECK(Has(onSystem, RetroScrapeCommands::FillScreenScraperCacheId));
        CHECK_FALSE(Has(onSystem, RetroScrapeCommands::ScrapeGameId));
        CHECK(Has(onSystem, RetroScrapeCommands::BulkClassifyId));
        const std::vector<std::string> onGame = contextIds("Games/Systems/snes/Mystic Quest");
        CHECK(Has(onGame, RetroScrapeCommands::ScrapeGameId));
        CHECK_FALSE(Has(onGame, RetroScrapeCommands::ScrapeSystemId));
        const std::vector<std::string> onSystems = contextIds("Games/Systems");
        CHECK(Has(onSystems, RetroScrapeCommands::ScrapeProjectId));
        CHECK(Has(onSystems, RetroScrapeCommands::FillScreenScraperCacheId));
    }

    TEST_CASE("enabled states: no project, no cache folder, the selection, and a running job")
    {
        {
            UiFixture none(true, false);
            RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*none.editor);
            extensions.Scrape().SetEnvironment(ScrapeEnvironment());
            for (const std::string_view id : ProjectIds)
                CHECK_FALSE(none.editor->Application().Commands().Find(std::string(id))->IsEnabled());
            CHECK(none.editor->Application().Commands().Find(std::string(RetroScrapeCommands::ScreenScraperAccountId))->IsEnabled());
        }
        {
            UiScrapeFixture noCache("UiScrapeNoCache");
            OneSlotProject(noCache);
            noCache.Open(false);
            for (const std::string_view id : ProjectIds)
                CHECK_FALSE(Enabled(noCache, id));
            CHECK(Enabled(noCache, RetroScrapeCommands::ScreenScraperAccountId));
            noCache.Scrape().ScrapeProject();
            CHECK_FALSE(noCache.Scrape().IsBusy());
        }
        UiScrapeFixture f("UiScrapeEnabled");
        OneSlotProject(f);
        f.Open();
        f.ui.editor->Selection().Clear();
        f.ui.Settle();
        CHECK(Enabled(f, RetroScrapeCommands::ScrapeProjectId));
        CHECK_FALSE(Enabled(f, RetroScrapeCommands::ScrapeSystemId));
        CHECK_FALSE(Enabled(f, RetroScrapeCommands::ScrapeGameId));
        CHECK(Enabled(f, RetroScrapeCommands::ScrapeSystemImagesId));
        CHECK(Enabled(f, RetroScrapeCommands::FillScreenScraperCacheId));
        CHECK(Enabled(f, RetroScrapeCommands::DownloadLaunchBoxDataId));
        CHECK(Enabled(f, RetroScrapeCommands::ScreenScraperAccountId));
        CHECK(Enabled(f, RetroScrapeCommands::ReevaluateBestMatchesId));
        CHECK(Enabled(f, RetroScrapeCommands::VerifyMediaCacheId));
        CHECK(Enabled(f, RetroScrapeCommands::UpdateScreenScraperCacheId));
        CHECK_FALSE(Enabled(f, RetroScrapeCommands::BulkClassifyId)); // needs a system or a game
        f.ui.Select("Games/Systems/snes");
        CHECK(Enabled(f, RetroScrapeCommands::BulkClassifyId));
        CHECK(Enabled(f, RetroScrapeCommands::ScrapeSystemId));
        CHECK_FALSE(Enabled(f, RetroScrapeCommands::ScrapeGameId));
        f.ui.Select("Games/Systems/snes/Mystic Quest");
        CHECK(Enabled(f, RetroScrapeCommands::ScrapeSystemId));
        CHECK(Enabled(f, RetroScrapeCommands::ScrapeGameId));

        // a running job disables all of them, the account dialog too
        f.ui.editor->Selection().Clear();
        f.Scrape().ScrapeProject();
        REQUIRE(f.extensions->Services().Jobs().IsBusy());
        for (const std::string_view id : AllIds)
            CHECK_FALSE(Enabled(f, id));
        f.Scrape().ScrapeProject();
        f.Scrape().ShowAccountDialog();
        CHECK(f.Scrape().AccountDialog() == nullptr);
        REQUIRE(f.WaitForRuns(1));
        for (const std::string_view id : {AllIds[0], AllIds[3], AllIds[4], AllIds[5], AllIds[6], AllIds[8], AllIds[9], AllIds[10]})
            CHECK(Enabled(f, id));
    }

    TEST_CASE("Scrape Project: progress dialog, one undo step, the report in the Output panel and in ScrapeReport.txt, nothing to do the second time")
    {
        UiScrapeFixture f("UiScrapeProject");
        OneSlotProject(f);
        f.Open();
        TestLogCapture log;
        const std::size_t undoBefore = f.ui.editor->Stack().Count();
        REQUIRE(GameMediaOf(f) == 0);

        f.Scrape().ScrapeProject();
        REQUIRE(f.extensions->Services().Jobs().IsBusy());
        GDEProgressDialog* progress = f.extensions->Services().Jobs().Dialog();
        REQUIRE(progress != nullptr);
        CHECK(progress->Title() == "Scrape Project");
        CHECK(progress->IsCancellable());
        CHECK_FALSE(f.Scrape().CanScrapeProject());
        REQUIRE(f.WaitForRuns(1));

        const ScrapeRunResult& run = f.Scrape().LastScrape();
        CHECK_FALSE(run.cancelled);
        CHECK(run.counts.slotsTotal == 2); // the two included games; the excluded one is not scraped
        CHECK(run.counts.slotsDone == 2);
        for (const ScrapeSlotResult& slot : run.slots)
            CHECK(slot.gameName != "Excluded Quest");
        const std::size_t images = ScrapeLogText::ImageCount(run);
        CHECK(images == 2);
        CHECK(f.Scrape().LastApply().gameMediaCreated == images);
        CHECK(GameMediaOf(f) == images);
        CHECK(f.ui.document->IsDirty());
        // one undo step with a clear text
        CHECK(f.ui.editor->Stack().Count() == undoBefore + 1);
        CHECK(f.ui.editor->Stack().UndoText().find("Scrape Project: 2 image(s)") != std::string::npos);
        // the report: Output panel, status text, file
        CHECK(f.Scrape().LastLogText().starts_with("Scrape Project: 2 of 2 image(s) done"));
        CHECK(log.Count(LogLevel::Info, "Scrape Project: 2 of 2 image(s) done") == 1);
        CHECK(log.Count(LogLevel::Info, "applied: 2 image(s) added to the project") == 1);
        CHECK(log.Count(LogLevel::Info, "(one undo step)") == 1);
        CHECK(f.Scrape().LastStatus().starts_with("Scrape Project: 2 of 2 image(s) done"));
        CHECK(fs::path(f.Scrape().LastReportFile()).filename() == "ScrapeReport.txt");
        CHECK(ReadText(f.data.project.Root() / "ScrapeReport.txt").find("RetroManager Scrape Report") == 0);
        CHECK(log.Count(LogLevel::Error, "") == 0);
        CHECK(log.Count(LogLevel::Warning, "") == 0);
        CHECK(fs::exists(f.data.cacheRoot / "MediaCache.dat"));

        // undo removes everything the run made, redo brings it back
        f.ui.editor->Stack().Undo();
        f.ui.Settle();
        CHECK(GameMediaOf(f) == 0);
        f.ui.editor->Stack().Redo();
        f.ui.Settle();
        CHECK(GameMediaOf(f) == images);

        // nothing left to scrape: no job, no request, no new undo step
        const std::size_t requests = f.data.http.Total();
        f.Scrape().ScrapeProject();
        CHECK_FALSE(f.extensions->Services().Jobs().IsBusy());
        CHECK(f.Scrape().LastStatus().starts_with("Scrape Project: nothing to scrape: 2 image(s) are already in the project"));
        CHECK(f.data.http.Total() == requests);
        CHECK(f.ui.editor->Stack().Count() == undoBefore + 1);
    }

    TEST_CASE("Changing a slot's source makes Scrape Game replace the image: one undo step, and no 'nothing to scrape'")
    {
        UiScrapeFixture f("UiScrapeConfigChange");
        f.data.AddGame("Mystic Quest");
        const UniqueId slotId = f.data.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly)->Id();
        f.Open();
        const auto sourceOfNode = [&]() {
            std::vector<MediaSource> sources;
            struct Walker
            {
                static void Run(const GDItem& item, std::vector<MediaSource>& out)
                {
                    for (const auto& child : item.Children())
                    {
                        if (const auto* media = dynamic_cast<const ScraperGameMedia*>(child.get()))
                            out.push_back(media->Source());
                        Run(*child, out);
                    }
                }
            };
            Walker::Run(*f.ui.document->Root(), sources);
            return sources;
        };

        // The user's steps: scrape the game (ScreenScraper only) ...
        f.ui.Select("Games/Systems/snes/Mystic Quest");
        f.Scrape().ScrapeGame();
        REQUIRE(f.WaitForRuns(1));
        REQUIRE(sourceOfNode() == std::vector<MediaSource>{MediaSource::ScreenScraper});
        const std::size_t undoAfterFirst = f.ui.editor->Stack().Count();

        // ... scraping again says there is nothing to do ...
        f.Scrape().ScrapeGame();
        CHECK(f.Scrape().LastStatus().starts_with("Scrape Game (Mystic Quest): nothing to scrape: 1 image(s) are already in the project"));

        // ... change the slot to LaunchBox only, through the document's command stack ...
        GDObject* slot = f.ui.document->Find(slotId);
        REQUIRE(slot != nullptr);
        const DDProperty* property = slot->FindProperty("Source");
        REQUIRE(property != nullptr);
        const auto* handler = dynamic_cast<const EnumTypeHandler*>(property->Handler());
        REQUIRE(handler != nullptr);
        auto command = GDSetPropertyCommand::Create(*slot, "Source", Value(*property->Handler(), *handler->ValueOf("LaunchBoxOnly")));
        REQUIRE(command.has_value());
        f.ui.editor->Stack().Execute(std::move(*command));
        const std::size_t undoBeforeSecond = f.ui.editor->Stack().Count();
        CHECK(undoBeforeSecond == undoAfterFirst + 1);

        // ... and scrape the game again: the image is replaced, with no "nothing to scrape".
        TestLogCapture log;
        f.Scrape().ScrapeGame();
        REQUIRE(f.WaitForRuns(2));
        CHECK(f.Scrape().LastStatus().find("nothing to scrape") == std::string::npos);
        CHECK(sourceOfNode() == std::vector<MediaSource>{MediaSource::LaunchBox});
        CHECK(f.ui.editor->Stack().Count() == undoBeforeSecond + 1);
        CHECK(f.Scrape().LastLogText().find("replaced: Mystic Quest [snes], Box: replaced, source ScreenScraper no longer allowed, now LaunchBox") != std::string::npos);
        CHECK(log.Count(LogLevel::Info, "replaced: Mystic Quest [snes], Box") == 1);
        CHECK(f.Scrape().LastLogText().find("(one undo step)") != std::string::npos);

        // one undo step brings the ScreenScraper image back
        f.ui.editor->Stack().Undo();
        f.ui.Settle();
        CHECK(sourceOfNode() == std::vector<MediaSource>{MediaSource::ScreenScraper});
        f.ui.editor->Stack().Redo();
        f.ui.Settle();
        CHECK(sourceOfNode() == std::vector<MediaSource>{MediaSource::LaunchBox});

        // it fits now
        f.Scrape().ScrapeGame();
        CHECK(f.Scrape().LastStatus().starts_with("Scrape Game (Mystic Quest): nothing to scrape: 1 image(s) are already in the project"));
    }

    TEST_CASE("Scrape System, Scrape Game and Scrape System Images cover exactly their scope")
    {
        UiScrapeFixture f("UiScrapeScopes");
        OneSlotProject(f);
        f.data.AddGame("Nes Quest", f.data.nes);
        f.data.AddSystemSlot("Photo", SystemImageMediaType::SystemPhoto, ImageSource::ScreenScraperOnly);
        f.Open();

        // the system images of the selected system: no game is scraped
        f.ui.Select("Games/Systems/snes");
        f.Scrape().ScrapeSystemImages();
        REQUIRE(f.WaitForRuns(1));
        REQUIRE_FALSE(f.Scrape().LastScrape().slots.empty());
        for (const ScrapeSlotResult& slot : f.Scrape().LastScrape().slots)
        {
            CHECK(slot.isSystemSlot);
            CHECK(slot.systemId == "snes");
        }
        CHECK(f.Scrape().LastApply().systemMediaCreated == 1);
        CHECK(f.ui.editor->Stack().UndoText().find("Scrape System Images (snes): ") != std::string::npos);

        // with nothing selected: every system (snes has its image already)
        f.ui.editor->Selection().Clear();
        f.Scrape().ScrapeSystemImages();
        REQUIRE(f.WaitForRuns(2));
        REQUIRE_FALSE(f.Scrape().LastScrape().slots.empty());
        for (const ScrapeSlotResult& slot : f.Scrape().LastScrape().slots)
        {
            CHECK(slot.isSystemSlot);
            CHECK(slot.systemId == "nes");
        }
        CHECK(f.Scrape().LastStatus().starts_with("Scrape System Images (all systems): "));

        // one system: only its games
        f.ui.Select("Games/Systems/nes");
        f.Scrape().ScrapeSystem();
        REQUIRE(f.WaitForRuns(3));
        REQUIRE_FALSE(f.Scrape().LastScrape().slots.empty());
        std::size_t gameSlots = 0;
        for (const ScrapeSlotResult& slot : f.Scrape().LastScrape().slots)
        {
            CHECK(slot.systemId == "nes");
            if (slot.isSystemSlot)
                continue; // the system's own image that is still missing is part of a system's scrape
            CHECK(slot.gameName == "Nes Quest");
            ++gameSlots;
        }
        CHECK(gameSlots == 1);
        CHECK(f.ui.editor->Stack().UndoText().find("Scrape System (nes): ") != std::string::npos);

        // a selected game is scraped even when it is not included
        f.ui.Select("Games/Systems/snes/Excluded Quest");
        f.Scrape().ScrapeGame();
        REQUIRE(f.WaitForRuns(4));
        REQUIRE_FALSE(f.Scrape().LastScrape().slots.empty());
        for (const ScrapeSlotResult& slot : f.Scrape().LastScrape().slots)
            CHECK(slot.gameName == "Excluded Quest");
        CHECK(f.ui.editor->Stack().UndoText().find("Scrape Game (Excluded Quest): ") != std::string::npos);
    }

    TEST_CASE("Cancel keeps what was found: the results so far are applied as one undo step, the report says cancelled, the next run finishes the rest")
    {
        UiScrapeFixture f("UiScrapeCancel");
        f.data.AddGame("Mystic Quest");
        f.data.AddGame("Star Raiders");
        f.data.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
        f.data.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::LaunchBoxOnly);
        f.Open();
        // the first LaunchBox image comes at once, the others wait as a slow server would
        f.gated.Gate("images.launchbox-app.com", 1);
        TestLogCapture log;
        const std::size_t undoBefore = f.ui.editor->Stack().Count();

        f.Scrape().ScrapeProject();
        REQUIRE(f.extensions->Services().Jobs().IsBusy());
        REQUIRE(f.PumpUntil([&] { return f.gated.Waiting() > 0; }));
        GDEProgressDialog* progress = f.extensions->Services().Jobs().Dialog();
        REQUIRE(progress != nullptr);
        REQUIRE(progress->CancelButton() != nullptr);
        progress->CancelButton()->Click();
        CHECK(progress->IsCancelling());
        REQUIRE(f.WaitForRuns(1));

        const ScrapeRunResult cancelled = f.Scrape().LastScrape();
        CHECK(cancelled.cancelled);
        const std::size_t images = ScrapeLogText::ImageCount(cancelled);
        CHECK(images < cancelled.counts.slotsTotal);
        CHECK(f.Scrape().LastApply().gameMediaCreated == images);
        CHECK(GameMediaOf(f) == images);
        CHECK(f.ui.editor->Stack().Count() == undoBefore + (images > 0 ? 1u : 0u));
        CHECK(f.Scrape().LastLogText().find("; cancelled") != std::string::npos);
        CHECK(log.Count(LogLevel::Info, "cancelled; the images found so far are in the cache and are added to the project") == 1);
        CHECK(ReadText(f.data.project.Root() / "ScrapeReport.txt").find("(the run was cancelled)") != std::string::npos);
        CHECK_FALSE(f.extensions->Services().Jobs().IsBusy());

        // the cache is consistent: the next run uses it and fills the rest
        f.gated.Release();
        f.Scrape().ScrapeProject();
        REQUIRE(f.WaitForRuns(2));
        CHECK_FALSE(f.Scrape().LastScrape().cancelled);
        CHECK(GameMediaOf(f) == images + ScrapeLogText::ImageCount(f.Scrape().LastScrape()));
        CHECK(f.Scrape().LastScrape().counts.failed == 0);
    }

    TEST_CASE("Cancel before the job has started changes nothing")
    {
        UiScrapeFixture f("UiScrapeCancelEarly");
        OneSlotProject(f);
        f.Open();
        const std::size_t undoBefore = f.ui.editor->Stack().Count();
        const std::size_t requests = f.data.http.Total();
        f.Scrape().ScrapeProject();
        GDEProgressDialog* progress = f.extensions->Services().Jobs().Dialog();
        REQUIRE(progress != nullptr);
        progress->CancelButton()->Click();
        REQUIRE(f.WaitForRuns(1));
        CHECK(f.Scrape().LastStatus() == "Scrape Project: cancelled");
        CHECK(f.data.http.Total() == requests);
        CHECK(GameMediaOf(f) == 0);
        CHECK(f.ui.editor->Stack().Count() == undoBefore);
        CHECK_FALSE(f.ui.document->IsDirty());
    }

    TEST_CASE("a scrape that cannot start says why in a message dialog and leaves the project alone")
    {
        UiScrapeFixture f("UiScrapeFail");
        OneSlotProject(f);
        f.Open();
        // the cache folder was removed
        fs::remove_all(f.data.cacheRoot);
        f.Scrape().ScrapeProject();
        GDEMessageDialog* message = f.Scrape().MessageDialog();
        REQUIRE(message != nullptr);
        CHECK(message->Message().find("scrape cache folder does not exist") != std::string::npos);
        CHECK(f.Scrape().IsBusy());
        CHECK_FALSE(f.extensions->Services().Jobs().IsBusy());
        CHECK_FALSE(f.Scrape().CanScrapeProject());
        message->Close(GDEDialogResult::Close);
        REQUIRE(f.WaitUntilIdle());
        CHECK(f.Scrape().CanScrapeProject());
        CHECK(GameMediaOf(f) == 0);
    }

    TEST_CASE("without ScreenScraper the scrape still runs on LaunchBox and the report says ScreenScraper was off")
    {
        UiScrapeFixture f("UiScrapeNoScreenScraper");
        f.data.AddGame("Mystic Quest");
        f.data.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
        f.Open();
        ScrapeEnvironment environment = f.Environment();
        environment.developerCredentials = std::make_pair(std::string(), std::string());
        f.Scrape().SetEnvironment(environment);
        f.Scrape().ScrapeProject();
        REQUIRE(f.WaitForRuns(1));
        CHECK(f.data.http.Count("jeuInfos.php") == 0);
        CHECK(f.data.http.Count("ssuserInfos.php") == 0);
        CHECK(f.Scrape().LastScrape().counts.downloaded == 1);
        CHECK(f.Scrape().LastLogText().find("ScreenScraper: off") != std::string::npos);
        CHECK(f.Scrape().LastLogText().find("note: ScreenScraper is not used: this build has no developer credentials") != std::string::npos);
    }

    TEST_CASE("Fill ScreenScraper Cache asks about every included game once, learns the game ids in one undo step and is resumable")
    {
        UiScrapeFixture f("UiScrapeFill");
        OneSlotProject(f);
        f.Open();
        TestLogCapture log;
        const std::size_t undoBefore = f.ui.editor->Stack().Count();
        f.Scrape().FillScreenScraperCache();
        REQUIRE(f.extensions->Services().Jobs().IsBusy());
        CHECK(f.extensions->Services().Jobs().Dialog()->Title() == "Fill ScreenScraper Cache (project)");
        REQUIRE(f.WaitForRuns(1));
        const ScreenScraperCacheFillResult& fill = f.Scrape().LastFill();
        CHECK(fill.counts.toFetch == 2); // the excluded game is not asked about
        CHECK(fill.counts.found == 2);
        CHECK(f.data.http.Count("jeuInfos.php") == 2);
        CHECK(f.Scrape().LastLogText().starts_with("Fill ScreenScraper Cache (project): 2 game(s) asked about: 2 found, 0 not found, 0 failed"));
        CHECK(log.Count(LogLevel::Info, "Fill ScreenScraper Cache (project): 2 game(s) asked about") == 1);
        CHECK(f.Scrape().LastApply().gameIdsLearned == 2);
        CHECK(f.ui.editor->Stack().Count() == undoBefore + 1);
        CHECK(f.ui.editor->Stack().UndoText().find("Fill ScreenScraper Cache (project): 2 game id(s)") != std::string::npos);
        // again: everything is known, nothing is asked
        f.Scrape().FillScreenScraperCache();
        REQUIRE(f.WaitForRuns(2));
        CHECK(f.Scrape().LastFill().counts.toFetch == 0);
        CHECK(f.Scrape().LastFill().counts.alreadyKnown == 2);
        CHECK(f.data.http.Count("jeuInfos.php") == 2);
        // a selected system without included games: nothing to do
        f.ui.Select("Games/Systems/nes");
        f.Scrape().FillScreenScraperCache();
        CHECK(f.Scrape().LastStatus() == "Fill ScreenScraper Cache (nes): nothing to do: no included game is in scope");
        CHECK_FALSE(f.extensions->Services().Jobs().IsBusy());
    }

    TEST_CASE("Fill ScreenScraper Cache without developer credentials says why in a message dialog")
    {
        UiScrapeFixture f("UiScrapeFillOff");
        OneSlotProject(f);
        f.Open();
        ScrapeEnvironment environment = f.Environment();
        environment.developerCredentials = std::make_pair(std::string(), std::string());
        f.Scrape().SetEnvironment(environment);
        f.Scrape().FillScreenScraperCache();
        REQUIRE(f.PumpUntil([&] { return f.Scrape().MessageDialog() != nullptr; }));
        CHECK(f.Scrape().MessageDialog()->Message().find("developer credentials") != std::string::npos);
        CHECK(f.data.http.Total() == 0);
        f.Scrape().MessageDialog()->Close(GDEDialogResult::Close);
        REQUIRE(f.WaitUntilIdle());
    }

    TEST_CASE("Download LaunchBox Data downloads, unpacks and indexes a made-up dump; a failed download leaves the old data")
    {
        UiScrapeFixture f("UiScrapeLaunchBox");
        OneSlotProject(f);
        f.Open();
        const fs::path folder = LaunchBoxFiles::FolderOf(f.data.cacheRoot);
        TestLogCapture log;
        auto client = std::make_shared<GDFakeHttpClient>();
        f.Scrape().SetEnvironment(f.Environment(client));

        // failure first: the old files stay
        fs::create_directories(folder);
        for (const char* name : {"Metadata.xml", "Mame.xml", "Files.xml"})
            std::ofstream(folder / name, std::ios::binary) << "old " << name;
        GDHttpResponse error;
        error.status = 500;
        error.body = "an error page";
        client->QueueResponse(error);
        f.Scrape().DownloadLaunchBoxData();
        REQUIRE(f.extensions->Services().Jobs().IsBusy());
        CHECK(f.extensions->Services().Jobs().Dialog()->Title() == "Download LaunchBox Data");
        REQUIRE(f.WaitForRuns(1));
        CHECK_FALSE(f.Scrape().LastLaunchBoxDownloaded());
        CHECK(ReadText(folder / "Metadata.xml") == "old Metadata.xml");
        CHECK(f.Scrape().LastLogText().find("failed; the LaunchBox data that was there before is unchanged") != std::string::npos);
        CHECK(log.Count(LogLevel::Warning, "failed:") >= 1);

        // success: replaced, and the index is built
        GDHttpResponse ok;
        ok.status = 200;
        ok.body = TestLaunchBoxData::ZipText();
        client->QueueResponse(ok);
        f.Scrape().DownloadLaunchBoxData();
        REQUIRE(f.WaitForRuns(2));
        CHECK(f.Scrape().LastLaunchBoxDownloaded());
        CHECK(f.Scrape().LastLaunchBoxIndexed());
        CHECK(ReadText(folder / "Metadata.xml") == TestLaunchBoxData::MetadataXml());
        CHECK(fs::exists(folder / LaunchBoxFiles::IndexFile));
        CHECK(f.Scrape().LastStatus() == "Download LaunchBox Data: done");
        CHECK(client->Requests().size() == 2);
        CHECK(client->Requests().back().url == LaunchBoxFiles::DumpUrl);
        // the project is not changed by it
        CHECK_FALSE(f.ui.document->IsDirty());

        // cancel before it starts: the data is as it was
        f.Scrape().DownloadLaunchBoxData();
        f.extensions->Services().Jobs().Dialog()->CancelButton()->Click();
        REQUIRE(f.WaitForRuns(3));
        CHECK(f.Scrape().LastStatus().find("cancelled; the LaunchBox data that was there before is unchanged") != std::string::npos);
        CHECK(client->Requests().size() == 2);
    }

    TEST_CASE("the account dialog: Test shows the limits or the reason, Save and Remove use the login store, the password is never shown or logged")
    {
        UiScrapeFixture f("UiScrapeAccount");
        OneSlotProject(f);
        f.Open();
        TestLogCapture log;
        const std::string password = "Pw-Xk93-Secret";
        const std::string userName = "someone.made.up";
        f.Scrape().ShowAccountDialog();
        RetroScreenScraperAccountDialog* dialog = f.Scrape().AccountDialog();
        REQUIRE(dialog != nullptr);
        CHECK(dialog->IsModal());
        CHECK(dialog->Title() == "ScreenScraper Account");
        CHECK(dialog->DeveloperLabel()->Text() == "Developer credentials: built into this program");
        CHECK(dialog->StoredLabel()->Text() == "No login stored: ScreenScraper is used anonymously");
        CHECK(dialog->PasswordField()->IsPasswordMode());
        CHECK_FALSE(dialog->UserNameField()->IsPasswordMode());
        CHECK_FALSE(f.Scrape().CanShowAccountDialog());
        CHECK_FALSE(Enabled(f, RetroScrapeCommands::ScrapeProjectId));

        const auto recording = [&] {
            GDEDrawList list;
            dialog->BuildDrawList(list);
            return GDEDrawListRecorder::Record(list);
        };
        const auto anywhere = [&](const std::string& needle) {
            std::string all = recording() + dialog->DeveloperLabel()->Text() + dialog->StoredLabel()->Text() + dialog->ResultLabel()->Text() + dialog->LimitsLabel()->Text();
            for (const LogEntry& entry : log.Entries())
                all += entry.message;
            return all.find(needle) != std::string::npos;
        };

        // only one of the two typed: nothing is asked
        dialog->UserNameField()->SetText(userName);
        dialog->RunTest();
        CHECK(dialog->ResultLabel()->Text().starts_with("Type both a user name and a password"));
        CHECK_FALSE(dialog->IsTesting());
        CHECK(f.data.http.Total() == 0);

        // Test with the typed login: on a worker thread, the limits of the account
        dialog->PasswordField()->SetText(password);
        CHECK(recording().find(std::string(password.size(), '*')) != std::string::npos);
        dialog->TestButton()->Click();
        CHECK(dialog->IsTesting());
        CHECK_FALSE(dialog->TestButton()->IsEnabled());
        REQUIRE(f.PumpUntil([&] { return dialog->TestCount() == 1; }));
        CHECK_FALSE(dialog->IsTesting());
        CHECK(dialog->TestButton()->IsEnabled());
        CHECK(dialog->ResultLabel()->Text() == "The login was accepted.");
        CHECK(dialog->LimitsLabel()->Text() == "Threads: 4; requests per day: 20000; requests per minute: 60; requests used today: 120");
        CHECK(f.data.http.Count("ssuserInfos.php") == 1);
        // the typed login was only tested, not stored
        CHECK_FALSE(f.logins->Get("RetroTools_ScreenScraper_User")->has_value());

        // a refused login: the reason, no limits
        f.data.http.Route("ssuserInfos.php", TestScrapeHttp::Answer(401, "Erreur de login"));
        dialog->RunTest();
        REQUIRE(f.PumpUntil([&] { return dialog->TestCount() == 2; }));
        CHECK(dialog->ResultLabel()->Text().starts_with("The test failed: "));
        CHECK(dialog->LimitsLabel()->Text().empty());
        f.data.http.Route("ssuserInfos.php", TestScrapeHttp::Answer(200, TestScreenScraperAnswers::UserInfo()));

        // Save: stored, the password field is emptied, the stored line names the user
        dialog->SaveButton()->Click();
        CHECK(dialog->ResultLabel()->Text() == "The login was saved.");
        CHECK(dialog->PasswordField()->Text().empty());
        CHECK(dialog->StoredLabel()->Text() == "Stored login: user name " + userName);
        const auto stored = f.logins->Get("RetroTools_ScreenScraper_User");
        REQUIRE(stored.has_value());
        REQUIRE(stored->has_value());
        CHECK((*stored)->userName == userName);
        CHECK((*stored)->password == password);

        // Test with nothing typed uses the stored login
        dialog->UserNameField()->SetText("");
        dialog->RunTest();
        REQUIRE(f.PumpUntil([&] { return dialog->TestCount() == 3; }));
        CHECK(dialog->ResultLabel()->Text() == "The login was accepted.");

        // Remove
        dialog->RemoveButton()->Click();
        CHECK(dialog->ResultLabel()->Text() == "The stored login was removed.");
        CHECK(dialog->StoredLabel()->Text() == "No login stored: ScreenScraper is used anonymously");
        CHECK_FALSE(f.logins->Get("RetroTools_ScreenScraper_User")->has_value());
        // a failing store is reported, not hidden
        f.logins->SetFailing(true);
        dialog->UserNameField()->SetText(userName);
        dialog->PasswordField()->SetText(password);
        dialog->SaveButton()->Click();
        CHECK(dialog->ResultLabel()->Text().starts_with("The login could not be saved: "));
        f.logins->SetFailing(false);

        // the password is nowhere in what the dialog shows or logs
        CHECK_FALSE(anywhere(password));
        CHECK(anywhere(userName)); // the user name is not a secret
        CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(f.Scrape().LastLogText()));
        for (const LogEntry& entry : log.Entries())
            CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(entry.message));
        // the dialog shows the user name; the log does not hold it
        for (const LogEntry& entry : log.Entries())
            CHECK(entry.message.find(userName) == std::string::npos);

        dialog->CloseButton()->Click();
        REQUIRE(f.WaitUntilIdle());
        CHECK(f.Scrape().AccountDialog() == nullptr);
        CHECK(f.Scrape().CanShowAccountDialog());
    }

    TEST_CASE("the account dialog of a build without developer credentials says so and does not ask")
    {
        UiScrapeFixture f("UiScrapeAccountNoDev");
        OneSlotProject(f);
        f.Open();
        ScrapeEnvironment environment = f.Environment();
        environment.developerCredentials = std::make_pair(std::string(), std::string());
        f.Scrape().SetEnvironment(environment);
        f.Scrape().ShowAccountDialog();
        RetroScreenScraperAccountDialog* dialog = f.Scrape().AccountDialog();
        REQUIRE(dialog != nullptr);
        CHECK(dialog->DeveloperLabel()->Text().starts_with("Developer credentials: not built into this program"));
        dialog->RunTest();
        CHECK(dialog->ResultLabel()->Text().find("no ScreenScraper developer credentials") != std::string::npos);
        CHECK(f.data.http.Total() == 0);
        dialog->CloseButton()->Click();
        REQUIRE(f.WaitUntilIdle());
    }

    TEST_CASE("closing the project while a scrape runs drops the job and applies nothing")
    {
        UiScrapeFixture f("UiScrapeClose");
        OneSlotProject(f);
        f.Open();
        f.Scrape().ScrapeProject();
        REQUIRE(f.extensions->Services().Jobs().IsBusy());
        f.ui.editor->Documents().RequestClose();
        if (GDEMessageDialog* prompt = f.ui.editor->Documents().PromptDialog())
            prompt->Close(GDEDialogResult::Discard);
        f.ui.Settle();
        CHECK_FALSE(f.extensions->Services().Jobs().IsBusy());
        CHECK_FALSE(f.Scrape().IsBusy());
        REQUIRE(f.WaitUntilIdle());
        CHECK(f.ui.editor->Documents().Current() == nullptr);
    }
}
