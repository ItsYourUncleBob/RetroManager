// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include "Application/GDEWindow.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Foundation/GDEEvent.h"
#include "Scraper/Media/MediaCacheSession.h"
#include "Support/TestLogCapture.h"
#include "UiMediaFixture.h"
#include "Views/RetroAlternativesGridView.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDELabel.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// The text of the scraped tree and the project's own commands, to compare before and after.
std::string Snapshot(UiMediaFixture& m)
{
    std::string text;
    struct Walker
    {
        static void Run(const GDItem& item, std::string& out)
        {
            for (const auto& child : item.Children())
            {
                out += std::string(child->Name()) + "|" + child->Id().ToString();
                if (const auto* media = dynamic_cast<const ScraperGameMedia*>(child.get()))
                    out += "|" + media->StorageLocation() + "|" + media->SourceUrl() + (media->Locked() ? "|L" : "") + (media->HasAlternatives() ? "|A" : "");
                out += "\n";
                Run(*child, out);
            }
        }
    };
    Walker::Run(*m.f.ui.document->Root(), text);
    return text;
}

// Opens the dialog of the Box cell of Mystic Quest (scraped first).
RetroAlternativesDialog* OpenBox(UiMediaFixture& m)
{
    m.ScrapeMystic();
    const int box = m.ItemOf("Box");
    REQUIRE(box >= 0);
    REQUIRE(m.Panel().ViewAlternatives(box));
    RetroAlternativesDialog* dialog = m.Panel().AlternativesDialog();
    REQUIRE(dialog != nullptr);
    return dialog;
}

bool WaitForSearch(UiMediaFixture& m, RetroAlternativesDialog& dialog)
{
    return m.f.PumpUntil([&] { return !dialog.IsSearching(); });
}

} // namespace

TEST_SUITE("RetroAlternativesDialog")
{
    TEST_CASE("It lists what the cache has at once, searches in the background, and new pictures appear as they arrive")
    {
        UiMediaFixture m("UiAltFetch");
        m.ScrapeMystic();
        const std::size_t recordsBefore = m.Cache().Records().size();
        const std::string before = Snapshot(m);
        const std::size_t undoBefore = m.UndoCount();
        REQUIRE(m.Panel().ViewAlternatives(m.ItemOf("Box")));
        RetroAlternativesDialog* dialog = m.Panel().AlternativesDialog();
        REQUIRE(dialog != nullptr);

        // At once: the cache's own pictures (the one in use at least), the current one marked.
        const int cached = dialog->Model().ItemCount();
        CHECK(cached >= 1);
        CHECK(dialog->Model().CurrentItem() >= 0);
        CHECK(dialog->Model().Look(dialog->Model().CurrentItem()).current);
        // The search runs on the workers and holds the cache: no scrape command can start on top of it.
        CHECK(dialog->WasSearchStarted());
        CHECK(dialog->IsSearching());
        CHECK(m.f.Scrape().IsBusy());
        CHECK(m.f.Scrape().HasExternalRun());
        CHECK_FALSE(m.f.Scrape().CanScrapeProject());
        CHECK_FALSE(m.f.Scrape().CanScrapeGame());
        CHECK_FALSE(m.f.Scrape().CanShowAccountDialog());
        CHECK(dialog->StatusLabel()->Text().starts_with("Searching..."));

        REQUIRE(WaitForSearch(m, *dialog));
        REQUIRE(m.f.WaitUntilIdle());
        CHECK_FALSE(m.f.Scrape().IsBusy()); // the reservation is back
        CHECK(m.f.Scrape().CanScrapeProject());
        CHECK(dialog->Model().ItemCount() > cached);
        CHECK(dialog->ArrivedCount() == static_cast<std::size_t>(dialog->Model().ItemCount() - cached));
        CHECK(dialog->Run().HasResult());
        CHECK(m.Cache().Records().size() == recordsBefore + dialog->ArrivedCount());
        CHECK(dialog->StatusLabel()->Text().find(" alternatives") != std::string::npos);
        // Each cell says where it is from and its pixel size.
        for (int i = 0; i < dialog->Model().ItemCount(); ++i)
        {
            const RetroMediaCellLook look = dialog->Model().Look(i);
            CHECK_FALSE(look.line1.empty());
            CHECK(look.line1 != "Unknown");
            CHECK(look.line3.find(" x ") != std::string::npos);
            CHECK(look.line2.empty()); // the chain has one type
        }
        // The search did not change the project, and it needed no undo step. HasAlternatives of the node is not written.
        CHECK(Snapshot(m) == before);
        CHECK(m.UndoCount() == undoBefore);
        // The mark of the slot in the panel is on after the fetch (the cache counts, not the node's flag).
        dialog->RequestClose();
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));
        CHECK(m.Panel().Model().HasAlternatives(m.ItemOf("Box")));
        CHECK(m.Panel().Model().Look(m.ItemOf("Box")).alternatives);
        CHECK(Snapshot(m) == before);
    }

    TEST_CASE("Select and Select and Make Preferred change the project in one undo step; only the second pins")
    {
        UiMediaFixture m("UiAltSelect");
        RetroAlternativesDialog* dialog = OpenBox(m);
        REQUIRE(WaitForSearch(m, *dialog));
        REQUIRE(m.f.WaitUntilIdle());
        REQUIRE(dialog->Model().ItemCount() > 1);
        const std::string before = Snapshot(m);
        const std::size_t undoBefore = m.UndoCount();
        int other = -1;
        for (int i = 0; i < dialog->Model().ItemCount(); ++i)
            if (!dialog->Model().EntryAt(i)->isCurrent)
                other = i;
        REQUIRE(other >= 0);
        const MediaRecord chosen = dialog->Model().EntryAt(other)->record;

        // Plain Select: the node follows, it is locked, and nothing is pinned.
        REQUIRE(dialog->SelectItem(other, false));
        CHECK(dialog->Selected().has_value());
        CHECK(dialog->Selected()->changed);
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));
        CHECK(m.UndoCount() == undoBefore + 1);
        CHECK(m.NodeOf("Box")->StorageLocation() == chosen.storageLocation.text);
        CHECK(m.NodeOf("Box")->Locked());
        CHECK(m.Panel().Model().CellAt(m.ItemOf("Box"))->locked);
        bool anyPinned = false;
        for (const auto& [id, record] : m.Cache().Records())
            anyPinned = anyPinned || record.IsPreferredFor(static_cast<std::int32_t>(GameImageMediaType::BoxFront));
        CHECK_FALSE(anyPinned);

        m.f.ui.editor->Stack().Undo();
        m.f.ui.Settle();
        CHECK(Snapshot(m) == before);

        // Select and Make Preferred: one more undo step, and the pin is in MediaCache.dat as it is on disk.
        REQUIRE(m.Panel().ViewAlternatives(m.ItemOf("Box")));
        dialog = m.Panel().AlternativesDialog();
        REQUIRE(dialog != nullptr);
        REQUIRE(WaitForSearch(m, *dialog));
        int again = -1;
        for (int i = 0; i < dialog->Model().ItemCount(); ++i)
            if (dialog->Model().EntryAt(i)->record.storageLocation.text == chosen.storageLocation.text)
                again = i;
        REQUIRE(again >= 0);
        REQUIRE(dialog->SelectItem(again, true));
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));
        CHECK(m.UndoCount() == undoBefore + 1);
        CHECK(m.NodeOf("Box")->StorageLocation() == chosen.storageLocation.text);
        const MediaCacheStore cache = m.Cache();
        bool pinned = false;
        for (const auto& [id, record] : cache.Records())
            if (record.storageLocation.text == chosen.storageLocation.text && record.IsPreferredFor(static_cast<std::int32_t>(GameImageMediaType::BoxFront)))
                pinned = true;
        CHECK(pinned);
        // The pin stays when the selection is undone.
        m.f.ui.editor->Stack().Undo();
        m.f.ui.Settle();
        pinned = false;
        for (const auto& [id, record] : m.Cache().Records())
            pinned = pinned || record.IsPreferredFor(static_cast<std::int32_t>(GameImageMediaType::BoxFront));
        CHECK(pinned);
    }

    TEST_CASE("A double click selects, a Shift double click selects and pins, the buttons and the context menu do the same")
    {
        UiMediaFixture m("UiAltGestures");
        RetroAlternativesDialog* dialog = OpenBox(m);
        REQUIRE(WaitForSearch(m, *dialog));
        REQUIRE(dialog->Model().ItemCount() > 1);
        REQUIRE(m.f.WaitUntilIdle());
        const std::size_t undoBefore = m.UndoCount();
        auto otherItem = [&] {
            for (int i = 0; i < dialog->Model().ItemCount(); ++i)
                if (!dialog->Model().EntryAt(i)->isCurrent)
                    return i;
            return -1;
        };
        const int first = otherItem();
        REQUIRE(first >= 0);
        const std::string chosen = dialog->Model().EntryAt(first)->record.storageLocation.text;

        // The context menu offers both for an item and neither for none.
        GDEMenuModel menu;
        dialog->BuildMenuFor(first, menu);
        REQUIRE(menu.Items().size() == 2);
        CHECK(menu.Items()[0].enabled);
        CHECK(menu.Items()[1].enabled);
        GDEMenuModel none;
        dialog->BuildMenuFor(99, none);
        CHECK_FALSE(none.Items()[0].enabled);

        // The buttons follow the grid's selection.
        const bool nothingSelected = dialog->Grid()->SelectedItems().empty();
        CHECK((nothingSelected ? !dialog->SelectButton()->IsEnabled() : true));
        dialog->Grid()->SetCurrentItem(first);
        CHECK(dialog->SelectButton()->IsEnabled());
        CHECK(dialog->PreferredButton()->IsEnabled());

        // A Shift double click: select and pin.
        dialog->Grid()->SetLastModifiers(GDEModifiers::Shift);
        dialog->Grid()->ItemActivated.Emit(first);
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));
        CHECK(m.UndoCount() == undoBefore + 1);
        CHECK(m.NodeOf("Box")->StorageLocation() == chosen);
        bool pinned = false;
        for (const auto& [id, record] : m.Cache().Records())
            pinned = pinned || (record.storageLocation.text == chosen && record.IsPreferredFor(static_cast<std::int32_t>(GameImageMediaType::BoxFront)));
        CHECK(pinned);
        m.f.ui.editor->Stack().Undo();
        m.f.ui.Settle();

        // The Select button, after the item was chosen in the grid.
        REQUIRE(m.Panel().ViewAlternatives(m.ItemOf("Box")));
        dialog = m.Panel().AlternativesDialog();
        REQUIRE(dialog != nullptr);
        REQUIRE(WaitForSearch(m, *dialog));
        dialog->Grid()->SetCurrentItem(first);
        dialog->SelectButton()->Clicked.Emit();
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));
        CHECK(m.UndoCount() == undoBefore + 1);
        CHECK(m.NodeOf("Box")->StorageLocation() == chosen);
        m.f.ui.editor->Stack().Undo();
        m.f.ui.Settle();

        // The context menu's Select and Make Preferred, and a plain double click through the model.
        REQUIRE(m.Panel().ViewAlternatives(m.ItemOf("Box")));
        dialog = m.Panel().AlternativesDialog();
        REQUIRE(WaitForSearch(m, *dialog));
        dialog->ExecuteMenuFor(first, RetroAlternativesDialog::TagSelectPreferred);
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));
        CHECK(m.NodeOf("Box")->StorageLocation() == chosen);
        m.f.ui.editor->Stack().Undo();
        m.f.ui.Settle();

        REQUIRE(m.Panel().ViewAlternatives(m.ItemOf("Box")));
        dialog = m.Panel().AlternativesDialog();
        REQUIRE(WaitForSearch(m, *dialog));
        dialog->Grid()->SetLastModifiers(GDEModifiers::None);
        dialog->Grid()->ItemActivated.Emit(first);
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));
        CHECK(m.NodeOf("Box")->StorageLocation() == chosen);
    }

    TEST_CASE("Closing during the search cancels it, leaves the project unchanged and gives the cache back")
    {
        UiMediaFixture m("UiAltClose");
        m.ScrapeMystic();
        const std::string before = Snapshot(m);
        const std::size_t undoBefore = m.UndoCount();
        // The first picture comes at once, the others wait as a slow server would.
        m.f.gated.Gate("images.launchbox-app.com", 1);
        REQUIRE(m.Panel().ViewAlternatives(m.ItemOf("Box")));
        RetroAlternativesDialog* dialog = m.Panel().AlternativesDialog();
        REQUIRE(dialog != nullptr);
        REQUIRE(m.f.PumpUntil([&] { return m.f.gated.Waiting() > 0; }));
        REQUIRE(m.f.PumpUntil([&] { return dialog->ArrivedCount() == 1; }));
        CHECK(dialog->Model().ItemCount() >= 2);
        CHECK(dialog->IsSearching());
        CHECK(m.f.Scrape().IsBusy());

        dialog->RequestClose();
        CHECK(dialog->StatusLabel()->Text().starts_with("Stopping the search"));
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));
        REQUIRE(m.f.WaitUntilIdle());
        CHECK_FALSE(m.f.Scrape().IsBusy());
        CHECK(m.f.Scrape().CanScrapeProject());
        CHECK(Snapshot(m) == before);
        CHECK(m.UndoCount() == undoBefore);
        // What arrived before the stop is in the cache and counted by the panel's mark.
        CHECK(m.Panel().Model().HasAlternatives(m.ItemOf("Box")));
        m.f.gated.Release();
    }

    TEST_CASE("A choice made during the search stops it first and is applied when it has stopped")
    {
        UiMediaFixture m("UiAltSelectWhileSearching");
        m.ScrapeMystic();
        const std::size_t undoBefore = m.UndoCount();
        m.f.gated.Gate("images.launchbox-app.com", 1);
        REQUIRE(m.Panel().ViewAlternatives(m.ItemOf("Box")));
        RetroAlternativesDialog* dialog = m.Panel().AlternativesDialog();
        REQUIRE(dialog != nullptr);
        REQUIRE(m.f.PumpUntil([&] { return dialog->ArrivedCount() == 1 && m.f.gated.Waiting() > 0; }));
        const int arrived = dialog->Model().ItemCount() - 1;
        const std::string chosen = dialog->Model().EntryAt(arrived)->record.storageLocation.text;
        CHECK(dialog->SelectItem(arrived, false));
        CHECK(dialog->StatusLabel()->Text().find("then selecting") != std::string::npos);
        CHECK(m.UndoCount() == undoBefore); // not yet: the cache is locked until the search has stopped
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));
        CHECK(m.UndoCount() == undoBefore + 1);
        CHECK(m.NodeOf("Box")->StorageLocation() == chosen);
        CHECK_FALSE(m.f.Scrape().IsBusy());
        m.f.gated.Release();
    }

    TEST_CASE("Opened while a scrape job runs it shows the cached pictures only, says so and starts nothing")
    {
        UiMediaFixture m("UiAltJobRuns");
        m.ScrapeMystic();
        m.f.gated.Gate("ssuserInfos", 0);
        m.f.ui.Select("Games/Systems/snes/Zeta Quest");
        m.f.Scrape().ScrapeGame();
        REQUIRE(m.f.PumpUntil([&] { return m.f.gated.Waiting() > 0; }));
        m.f.ui.Select(UiMediaFixture::MysticPath);
        const int box = m.ItemOf("Box");
        REQUIRE(box >= 0);
        REQUIRE(m.Panel().ViewAlternatives(box));
        RetroAlternativesDialog* dialog = m.Panel().AlternativesDialog();
        REQUIRE(dialog != nullptr);
        CHECK(dialog->IsCachedOnly());
        CHECK_FALSE(dialog->WasSearchStarted());
        CHECK_FALSE(dialog->IsSearching());
        CHECK(dialog->StatusLabel()->Text().find("A job is running") != std::string::npos);
        CHECK(dialog->Model().ItemCount() >= 1);
        // It does not take over the job's cache.
        CHECK_FALSE(m.f.Scrape().HasExternalRun());
        dialog->RequestClose();
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));
        m.f.gated.Release();
        REQUIRE(m.f.WaitForRuns(2));
    }

    TEST_CASE("A choice that cannot be made is logged and shown, and the dialog stays open")
    {
        UiMediaFixture m("UiAltFail");
        RetroAlternativesDialog* dialog = OpenBox(m);
        REQUIRE(WaitForSearch(m, *dialog));
        REQUIRE(m.f.WaitUntilIdle());
        int other = -1;
        for (int i = 0; i < dialog->Model().ItemCount(); ++i)
            if (!dialog->Model().EntryAt(i)->isCurrent)
                other = i;
        REQUIRE(other >= 0);
        const std::size_t undoBefore = m.UndoCount();
        TestLogCapture log;
        {
            // Another program holds the cache.
            auto held = MediaCacheSession::Open(m.f.data.cacheRoot);
            REQUIRE(held.has_value());
            CHECK_FALSE(dialog->SelectItem(other, false));
            CHECK(m.UndoCount() == undoBefore);
            CHECK(log.Count(LogLevel::Error, "Alternatives") == 1);
            CHECK_FALSE(dialog->LastError().empty());
            CHECK(dialog->MessageDialog() != nullptr);
            CHECK(m.Panel().AlternativesDialog() == dialog);
            CHECK_FALSE(dialog->Selected().has_value());
        }
        m.f.ui.editor->Application().ProcessPending();
        // The same choice works once the cache is free.
        if (dialog->MessageDialog() != nullptr)
            dialog->MessageDialog()->Close(GDEDialogResult::Close);
        m.f.ui.editor->Application().ProcessPending();
        CHECK(dialog->SelectItem(other, false));
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));
        CHECK(m.UndoCount() == undoBefore + 1);
    }

    TEST_CASE("An orphaned node and a system slot open the dialog too (cached pictures; a node no slot owns is not searched)")
    {
        UiMediaFixture m("UiAltKinds", false);
        m.f.data.AddSystemSlot("Photo", SystemImageMediaType::SystemPhoto, ImageSource::ScreenScraperOnly);
        m.f.Open();
        m.ScrapeMystic();
        // The orphan: the Logo node unplugged from its slot.
        ScraperGameMedia* logo = m.NodeOf("Logo");
        REQUIRE(logo != nullptr);
        const std::string location = logo->StorageLocation();
        logo->SetConfigRefRef(ObjectRef());
        m.Panel().Refresh();
        const int orphan = m.ItemOf("Clear Logo (no slot)");
        REQUIRE(orphan >= 0);
        REQUIRE(m.Panel().ViewAlternatives(orphan));
        RetroAlternativesDialog* dialog = m.Panel().AlternativesDialog();
        REQUIRE(dialog != nullptr);
        CHECK(dialog->IsCachedOnly());
        CHECK_FALSE(dialog->WasSearchStarted());
        CHECK_FALSE(m.f.Scrape().IsBusy());
        CHECK(dialog->StatusLabel()->Text().find("belongs to no slot") != std::string::npos);
        REQUIRE(dialog->Model().ItemCount() >= 1);
        CHECK(dialog->Model().Look(0).current);
        REQUIRE(dialog->SelectItem(0, false));
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));

        // A system slot: scrape the system images, then look at the slot.
        m.f.ui.Select("Games/Systems/snes");
        m.f.Scrape().ScrapeSystemImages();
        REQUIRE(m.f.WaitForRuns(2));
        const int photo = m.ItemOf("Photo");
        REQUIRE(photo >= 0);
        CHECK(m.Panel().Model().CellAt(photo)->resolved);
        CHECK(m.Panel().Model().CellAt(photo)->kind == MediaCell::Kind::SystemSlot);
        CHECK_FALSE(m.Panel().Model().CellAt(photo)->lockable);
        REQUIRE(m.Panel().ViewAlternatives(photo));
        dialog = m.Panel().AlternativesDialog();
        REQUIRE(dialog != nullptr);
        CHECK(dialog->Model().ItemCount() >= 1);
        REQUIRE(WaitForSearch(m, *dialog));
        CHECK(dialog->StatusLabel()->Text().find("alternative") != std::string::npos);
        dialog->RequestClose();
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));
        CHECK_FALSE(m.f.Scrape().IsBusy());
    }

    TEST_CASE("Escape and the Close button close at once when nothing runs")
    {
        UiMediaFixture m("UiAltEscape");
        m.ScrapeMystic();
        REQUIRE(m.Panel().ViewAlternatives(m.ItemOf("Box")));
        RetroAlternativesDialog* dialog = m.Panel().AlternativesDialog();
        REQUIRE(dialog != nullptr);
        REQUIRE(WaitForSearch(m, *dialog));
        const std::size_t undoBefore = m.UndoCount();
        dialog->CloseButton()->Clicked.Emit();
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));
        CHECK(m.UndoCount() == undoBefore);
        REQUIRE(m.Panel().ViewAlternatives(m.ItemOf("Box")));
        dialog = m.Panel().AlternativesDialog();
        REQUIRE(WaitForSearch(m, *dialog));
        dialog->RequestCancel();
        REQUIRE(m.f.PumpUntil([&] { return m.Panel().AlternativesDialog() == nullptr; }));
    }
}
