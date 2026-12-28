// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

#include "Application/GDEThumbnailCache.h"
#include "Commands/GDECommandRegistry.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Path.h"
#include "Scraper/Pixelcade/PixelcadeAccept.h"
#include "Support/TestPng.h"
#include "UiScrapeFixture.h"
#include "UiTestSupport.h"
#include "Views/RetroEditorExtensions.h"
#include "Views/RetroPixelcadeReviewDialog.h"
#include "Views/RetroScrapeCommands.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDEGridView.h"
#include "Widgets/GDELabel.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

namespace
{

// A real editor on a made-up project with a Pixelcade marquee folder, a "Marquee" slot that asks Pixelcade only, and games whose names match the
// marquee files only roughly ("Quest Alpha" and "snes-Return of Quest Alpha.png"), so that every game is a questionable match.
struct UiPixelcadeFixture
{
    static constexpr std::chrono::seconds Timeout{60};

    UiScrapeFixture f;
    UiFixture& ui;
    RetroEditorExtensions* extensions = nullptr;
    fs::path folder;
    ScraperGameMediaConfig* slot = nullptr;
    ScraperConfig* config = nullptr;

    explicit UiPixelcadeFixture(const std::string& name, const std::vector<std::string>& games, bool pixelcadeSlot = true, bool setFolder = true,
                                bool exactNames = false)
        : f(name), ui(f.ui)
    {
        folder = f.data.project.Root() / "marquees";
        fs::create_directories(folder);
        config = f.data.config;
        slot = f.data.AddSlot("Marquee", GameImageMediaType::Marquee, pixelcadeSlot ? ImageSource::PixelcadeOnly : ImageSource::LaunchBoxOnly);
        for (const std::string& game : games)
        {
            f.data.AddGame(game);
            const std::vector<std::byte> bytes = TestPng::Build(16, 8);
            std::ofstream out(folder / ((exactNames ? "snes-" : "snes-Return of ") + game + ".png"), std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }
        if (setFolder)
            config->SetPixelcadeMarqueesPath(Path::ToUtf8(folder));
        f.Open();
        extensions = f.extensions;
    }

    RetroScrapeCommands& Scrape() { return extensions->Scrape(); }

    RetroPixelcadeReviewDialog& Open()
    {
        ui.editor->Selection().Clear();
        Scrape().ReviewPixelcadeMatches();
        REQUIRE(Scrape().ReviewDialog() != nullptr);
        ui.Settle();
        return *Scrape().ReviewDialog();
    }

    template <class Condition>
    bool PumpUntil(Condition condition)
    {
        const auto end = std::chrono::steady_clock::now() + Timeout;
        while (!condition())
        {
            if (std::chrono::steady_clock::now() > end)
                return false;
            ui.editor->Application().ProcessPending();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    }

    std::size_t NodeCount() const
    {
        std::size_t count = 0;
        Walk(*ui.document->Root(), count);
        return count;
    }

    ScraperGameMedia* NodeOf(const std::string& game) const { return Find(*ui.document->Root(), game); }

    std::size_t UndoCount() { return ui.editor->Stack().Count(); }

private:
    static void Walk(const GDItem& item, std::size_t& count)
    {
        for (const auto& child : item.Children())
        {
            count += dynamic_cast<const ScraperGameMedia*>(child.get()) != nullptr ? 1 : 0;
            Walk(*child, count);
        }
    }
    static ScraperGameMedia* Find(GDItem& item, const std::string& game)
    {
        for (const auto& child : item.Children())
        {
            if (auto* media = dynamic_cast<ScraperGameMedia*>(child.get()); media != nullptr && media->Owner() != nullptr && media->Owner()->Name() == game)
                return media;
            if (ScraperGameMedia* found = Find(*child, game))
                return found;
        }
        return nullptr;
    }
};

} // namespace

TEST_SUITE("RetroPixelcadeReview")
{
    TEST_CASE("The command is registered, in the Scrape submenu, and opens a dialog that lists the questionable matches")
    {
        UiPixelcadeFixture f("UiPixelcadeList", {"Quest Alpha", "Quest Beta", "Zeta Quest"});
        const GDECommand* command = f.ui.editor->Application().Commands().Find(std::string(RetroScrapeCommands::ReviewPixelcadeMatchesId));
        REQUIRE(command != nullptr);
        CHECK(command->Label() == "Review Pixelcade Matches...");
        CHECK(command->IsEnabled());
        CHECK(command->DefaultChord().empty());

        RetroPixelcadeReviewDialog& dialog = f.Open();
        CHECK_FALSE(command->IsEnabled());
        CHECK(dialog.Total() == 3);
        CHECK(dialog.Entries().size() == 3);
        CHECK(dialog.CountLabel()->Text() == "3 questionable matches; 0 accepted");
        CHECK(dialog.StateText().empty());
        CHECK(dialog.Grid()->IsVisible());
        CHECK(dialog.PageLabel()->Text() == "Page 1 of 1, 3 matches");
        REQUIRE(dialog.Model().ItemCount() == 3);
        const RetroMediaCellLook look = dialog.Model().Look(0);
        CHECK(look.line1 == "Quest Alpha");
        CHECK(look.line2 == "Quest Alpha.sfc");
        CHECK(look.line3.starts_with("snes-Return of Quest Alpha.png ("));
        CHECK(look.line3.ends_with("%)"));
        CHECK(look.file == fs::absolute(f.folder / "snes-Return of Quest Alpha.png").lexically_normal().generic_string());
        const std::string tip = dialog.Model().ToolTipOfItem(0);
        CHECK(tip.find("Quest Alpha") != std::string::npos);
        CHECK(tip.find("snes-Return of Quest Alpha.png") != std::string::npos);
        // The first row is selected, so that Accept and Skip can act.
        CHECK(dialog.AcceptButton()->IsEnabled());
        CHECK(dialog.SkipButton()->IsEnabled());
        CHECK(dialog.AcceptAllButton()->IsEnabled());
        CHECK_FALSE(dialog.PrevButton()->IsEnabled());
        CHECK_FALSE(dialog.NextButton()->IsEnabled());
        // The marquee thumbnail is decoded on a worker.
        CHECK(dialog.Thumbnails().Request(look.file) == nullptr);
        REQUIRE(f.PumpUntil([&] { return dialog.Thumbnails().StateOf(look.file) == GDEThumbnailState::Ready; }));
        REQUIRE(dialog.Thumbnails().Get(look.file) != nullptr);
        CHECK(dialog.Thumbnails().Get(look.file)->width == 16);
        // Nothing changed in the project by looking.
        CHECK(f.UndoCount() == 0);
        CHECK(f.NodeCount() == 0);
        dialog.Close(GDEDialogResult::Close);
        f.ui.Settle();
        CHECK(f.Scrape().ReviewDialog() == nullptr);
        CHECK(command->IsEnabled());
    }

    TEST_CASE("Accept uses the marquee for the slot and locks it, as one undo step; the row leaves; undo takes it back")
    {
        UiPixelcadeFixture f("UiPixelcadeAccept", {"Quest Alpha", "Quest Beta", "Zeta Quest"});
        RetroPixelcadeReviewDialog& dialog = f.Open();
        const std::size_t undo = f.UndoCount();
        REQUIRE(dialog.Accept(0));
        CHECK(f.UndoCount() == undo + 1);
        CHECK(f.ui.editor->Stack().UndoText().find("Accept Pixelcade Marquee") != std::string::npos);
        ScraperGameMedia* node = f.NodeOf("Quest Alpha");
        REQUIRE(node != nullptr);
        CHECK(node->Locked());
        CHECK(node->Source() == MediaSource::Pixelcade);
        CHECK(node->StorageLocation() == fs::absolute(f.folder / "snes-Return of Quest Alpha.png").lexically_normal().generic_string());
        CHECK(node->ConfigRefRef().id == f.slot->Id());
        // The row left: two are left and the count line says what happened.
        CHECK(dialog.Entries().size() == 2);
        CHECK(dialog.Model().ItemCount() == 2);
        CHECK(dialog.Model().Look(0).line1 == "Quest Beta");
        CHECK(dialog.CountLabel()->Text() == "3 questionable matches; 1 accepted");
        CHECK(dialog.AcceptedCount() == 1);

        // Undo restores the project (the list in the dialog is a copy made when it opened, and keeps its decisions).
        f.ui.editor->Stack().Undo();
        CHECK(f.NodeCount() == 0);
        f.ui.editor->Stack().Redo();
        CHECK(f.NodeOf("Quest Alpha") != nullptr);
    }

    TEST_CASE("Skip drops the row and changes nothing; Accept All Shown takes the rest as one undo step")
    {
        UiPixelcadeFixture f("UiPixelcadeAll", {"Quest Alpha", "Quest Beta", "Zeta Quest"});
        RetroPixelcadeReviewDialog& dialog = f.Open();
        const std::size_t undo = f.UndoCount();
        REQUIRE(dialog.Skip(0));
        CHECK(f.UndoCount() == undo);
        CHECK(f.NodeCount() == 0);
        CHECK(dialog.Entries().size() == 2);
        CHECK(dialog.SkippedCount() == 1);
        CHECK(dialog.CountLabel()->Text() == "3 questionable matches; 0 accepted; 1 skipped");

        REQUIRE(dialog.AcceptAllShown() == 2);
        CHECK(f.UndoCount() == undo + 1);
        CHECK(f.ui.editor->Stack().UndoText().find("Accept 2 Pixelcade Marquees") != std::string::npos);
        CHECK(f.NodeCount() == 2);
        CHECK(f.NodeOf("Quest Alpha") == nullptr);
        REQUIRE(f.NodeOf("Quest Beta") != nullptr);
        CHECK(f.NodeOf("Quest Beta")->Locked());
        CHECK(f.NodeOf("Zeta Quest")->Locked());
        CHECK(dialog.Entries().empty());
        CHECK(dialog.CountLabel()->Text() == "3 questionable matches; 2 accepted; 1 skipped");
        CHECK(dialog.StateText() == "Nothing left to review: 2 accepted, 1 skipped.");
        CHECK(dialog.StateLabel()->IsVisible());
        CHECK_FALSE(dialog.Grid()->IsVisible());
        CHECK_FALSE(dialog.AcceptAllButton()->IsEnabled());

        f.ui.editor->Stack().Undo();
        CHECK(f.NodeCount() == 0);
    }

    TEST_CASE("Rows that are refused stay with the reason shown and the others are accepted")
    {
        UiPixelcadeFixture f("UiPixelcadeRefused", {"Quest Alpha", "Quest Beta"});
        RetroPixelcadeReviewDialog& dialog = f.Open();
        // Another picture is accepted for Quest Beta's slot first (outside the dialog) and locked: the dialog's entry for it is refused.
        const fs::path other = f.f.data.project.Root() / "elsewhere.png";
        {
            const std::vector<std::byte> bytes = TestPng::Build(8, 8);
            std::ofstream out(other, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }
        PixelcadeReviewEntry entry = dialog.Entries()[1];
        entry.file = other;
        entry.fileName = "elsewhere.png";
        REQUIRE(PixelcadeAccept::Accept(*f.ui.document, f.ui.editor->Stack(), entry).has_value());
        const std::size_t undo = f.UndoCount();
        CHECK(dialog.AcceptAllShown() == 1);
        CHECK(f.UndoCount() == undo + 1);
        CHECK(dialog.Entries().size() == 1);
        CHECK(dialog.Entries()[0].gameName == "Quest Beta");
        REQUIRE(dialog.MessageDialog() != nullptr);
        CHECK(dialog.LastError().find("Quest Beta") != std::string::npos);
        CHECK(dialog.LastError().find("locked") != std::string::npos);
        CHECK(dialog.CountLabel()->Text() == "2 questionable matches; 1 accepted");
        dialog.MessageDialog()->Close(GDEDialogResult::Close);
        f.ui.Settle();
        CHECK(dialog.MessageDialog() == nullptr);
    }

    TEST_CASE("Pages of 24 rows, Prev and Next, and Accept All Shown takes the page only")
    {
        std::vector<std::string> games;
        const char* words[] = {"Alpha", "Bravo",  "Charlie", "Delta",  "Echo",   "Foxtrot", "Golf",   "Hotel",   "India",  "Juliet", "Kilo",   "Lima",  "Mike",
                               "Nova",  "Oscar",  "Papa",    "Quebec", "Romeo",  "Sierra",  "Tango",  "Uniform", "Victor", "Whiskey", "Xray",  "Yankee", "Zulu"};
        for (const char* word : words)
            games.push_back(std::string(word) + " Warriors");
        UiPixelcadeFixture f("UiPixelcadePages", games);
        RetroPixelcadeReviewDialog& dialog = f.Open();
        REQUIRE(dialog.Total() == 26);
        CHECK(dialog.PageCount() == 2);
        CHECK(dialog.Model().ItemCount() == 24);
        CHECK(dialog.PageLabel()->Text() == "Page 1 of 2, 26 matches");
        CHECK(dialog.NextButton()->IsEnabled());
        CHECK_FALSE(dialog.PrevButton()->IsEnabled());
        dialog.NextPage();
        CHECK(dialog.PageIndex() == 1);
        CHECK(dialog.Model().ItemCount() == 2);
        CHECK(dialog.PageLabel()->Text() == "Page 2 of 2, 26 matches");
        CHECK(dialog.PrevButton()->IsEnabled());
        CHECK_FALSE(dialog.NextButton()->IsEnabled());
        dialog.PrevPage();
        CHECK(dialog.PageIndex() == 0);
        const std::size_t undo = f.UndoCount();
        REQUIRE(dialog.AcceptAllShown() == 24);
        CHECK(f.UndoCount() == undo + 1);
        CHECK(f.NodeCount() == 24);
        CHECK(dialog.Entries().size() == 2);
        CHECK(dialog.PageCount() == 1);
        CHECK(dialog.Model().ItemCount() == 2);
        CHECK(dialog.CountLabel()->Text() == "26 questionable matches; 24 accepted");
    }

    TEST_CASE("The empty states say why: no folder, a folder that is gone, no slot that asks Pixelcade, nothing questionable")
    {
        {
            UiPixelcadeFixture f("UiPixelcadeNoFolder", {"Quest Alpha"}, true, false);
            RetroPixelcadeReviewDialog& dialog = f.Open();
            CHECK(dialog.Total() == 0);
            CHECK(dialog.StateText().find("ScraperConfig.PixelcadeMarqueesPath") != std::string::npos);
            CHECK(dialog.StateText().find("not set") != std::string::npos);
            CHECK(dialog.StateLabel()->IsVisible());
            CHECK_FALSE(dialog.Grid()->IsVisible());
            CHECK(dialog.CountLabel()->Text() == "0 questionable matches; 0 accepted");
            CHECK_FALSE(dialog.AcceptAllButton()->IsEnabled());
            CHECK_FALSE(dialog.AcceptButton()->IsEnabled());
        }
        {
            UiPixelcadeFixture f("UiPixelcadeGone", {"Quest Alpha"});
            f.ui.document = f.ui.editor->Documents().Current();
            auto* config = dynamic_cast<ScraperConfig*>(f.ui.document->Find(f.config->Id()));
            REQUIRE(config != nullptr);
            config->SetPixelcadeMarqueesPath(Path::ToUtf8(f.f.data.project.Root() / "no such folder"));
            RetroPixelcadeReviewDialog& dialog = f.Open();
            CHECK(dialog.StateText().find("does not exist") != std::string::npos);
            CHECK(dialog.StateText().find("ScraperConfig.PixelcadeMarqueesPath") != std::string::npos);
        }
        {
            UiPixelcadeFixture f("UiPixelcadeNoSlot", {"Quest Alpha"}, false);
            RetroPixelcadeReviewDialog& dialog = f.Open();
            CHECK(dialog.StateText().find("No slot of the scraper configuration asks Pixelcade") != std::string::npos);
            CHECK(dialog.StateText().find("PixelcadeOnly") != std::string::npos);
        }
        {
            // A game whose name is exactly a marquee file's is a confident match: nothing to review.
            UiPixelcadeFixture f("UiPixelcadeNothing", {"Quest Alpha"}, true, true, true);
            RetroPixelcadeReviewDialog& dialog = f.Open();
            CHECK(dialog.Total() == 0);
            CHECK(dialog.StateText() == "Nothing to review: of 1 slot looked at, 1 matched confidently and 0 matched nothing.");
            CHECK(dialog.CountLabel()->Text() == "0 questionable matches; 0 accepted");
        }
    }
}
