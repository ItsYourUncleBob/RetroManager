// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "Dialogs/GDEDialog.h"
#include "Properties/GDECollectionRow.h"
#include "Properties/GDEWidgetFactory.h"
#include "Systems/RetroSystemLabels.h"
#include "Systems/RetroSystemTableService.h"
#include "UiTestSupport.h"
#include "Views/RetroSystemListModel.h"
#include "Views/RetroSystemPickerDialog.h"
#include "Views/RetroSystemRow.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDEListView.h"
#include "Widgets/GDETextField.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

TEST_CASE("The RetroSystem widget is registered on both sides")
{
    CHECK(GDEWidgetFactory::IsRegistered("RetroSystem"));
    const DDProperty* property = GDDescription::Instance().FindClass("RetroSystem")->FindProperty("System");
    REQUIRE(property != nullptr);
    REQUIRE(property->Widget());
    CHECK(property->Widget()->name == "RetroSystem");
}

TEST_CASE("The System property shows 'Display Name (id)' and marks an unknown id")
{
    UiFixture f;
    f.Select("Games/Systems/snes");
    RetroSystemRow& row = f.RowOf<RetroSystemRow>("System");
    CHECK_FALSE(row.IsPlainText());
    CHECK(row.Field()->Text() == RetroSystemTableService::Table().DisplayName("snes") + " (snes)");
    CHECK(row.Field()->Text().find("(snes)") != std::string::npos);

    REQUIRE(f.Find("Games/Systems/snes").SetProperty("System", Value::From(std::string("zx81"))).has_value());
    f.Settle();
    CHECK(f.RowOf<RetroSystemRow>("System").Field()->Text() == "zx81 (unknown system)");
}

TEST_CASE("Choosing a system in the picker writes its id as one undoable change")
{
    UiFixture f;
    f.Select("Games/Systems/snes");
    RetroSystemRow& row = f.RowOf<RetroSystemRow>("System");
    const std::size_t before = f.editor->Stack().Count();

    row.OpenPicker();
    RetroSystemPickerDialog* picker = row.Picker();
    REQUIRE(picker != nullptr);
    CHECK(picker->SelectedId() == "snes"); // the current value starts selected

    // The list is sorted by display name and the search narrows it.
    const RetroSystemListModel& model = picker->Model();
    REQUIRE(model.RowCount() == static_cast<int>(RetroSystemTableService::Table().Systems().size()));
    CHECK(model.InfoAt(0)->displayName != "");
    CHECK(RetroSystemLabels::SortedByName(RetroSystemTableService::Table()).front() == model.InfoAt(0));
    CHECK(model.RowText(model.RowOfId("snes")) == RetroSystemLabels::Label(*RetroSystemTableService::Table().Find("snes")));
    picker->SetSearchText("nes");
    CHECK(model.RowCount() < static_cast<int>(RetroSystemTableService::Table().Systems().size()));
    CHECK(model.RowOfId("nes") >= 0);
    REQUIRE(picker->SelectId("nes"));
    CHECK(picker->OkButton()->IsEnabled());

    picker->Close(GDEDialogResult::Ok);
    f.Settle();
    CHECK(f.Text("Games/Systems/snes", "System") == "nes"); // the item keeps its name, the property changed
    CHECK(f.editor->Stack().Count() == before + 1);
    f.editor->Stack().Undo();
    f.Settle();
    CHECK(f.Text("Games/Systems/snes", "System") == "snes");
}

TEST_CASE("Cancelling the picker writes nothing")
{
    UiFixture f;
    f.Select("Games/Systems/snes");
    RetroSystemRow& row = f.RowOf<RetroSystemRow>("System");
    const std::size_t before = f.editor->Stack().Count();
    row.OpenPicker();
    REQUIRE(row.Picker() != nullptr);
    REQUIRE(row.Picker()->SelectId("nes"));
    row.Picker()->Close(GDEDialogResult::Cancel);
    f.Settle();
    CHECK(f.editor->Stack().Count() == before);
    CHECK(f.Text("Games/Systems/snes", "System") == "snes");
    CHECK(row.Picker() == nullptr);
}

TEST_CASE("A selection change while the picker is open drops its result")
{
    UiFixture f;
    f.Select("Games/Systems/snes");
    RetroSystemRow& row = f.RowOf<RetroSystemRow>("System");
    row.OpenPicker();
    RetroSystemPickerDialog* picker = row.Picker();
    REQUIRE(picker != nullptr);
    REQUIRE(picker->SelectId("nes"));
    f.Select("Games/Systems/nes");
    // The panel closed its rows (and the picker with them) when the selection changed.
    f.Settle();
    CHECK(f.Text("Games/Systems/snes", "System") == "snes");
    CHECK(f.Text("Games/Systems/nes", "System") == "nes");
}

TEST_CASE("Without a system table the row is a plain text field for the id")
{
    UiFixture f(false);
    f.Select("Games/Systems/snes");
    RetroSystemRow& row = f.RowOf<RetroSystemRow>("System");
    CHECK(row.IsPlainText());
    CHECK(row.PickButton() == nullptr);
    CHECK(row.Field()->Text() == "snes");

    row.Field()->SetText("nes");
    row.Field()->EditingFinished.Emit();
    f.Settle();
    CHECK(f.Text("Games/Systems/snes", "System") == "nes");
}

TEST_CASE("A list of system ids is the collection row with a system row for each element")
{
    UiFixture f;
    f.Select("Scraper/Scraper Config/All Systems");
    GDECollectionRow& list = f.RowOf<GDECollectionRow>("SpecificSystems");
    REQUIRE(list.LineCount() == 2);
    auto* first = dynamic_cast<RetroSystemRow*>(list.ElementRow(0));
    auto* second = dynamic_cast<RetroSystemRow*>(list.ElementRow(1));
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);
    CHECK(first->IsCompact());
    CHECK(first->Field()->Text() == RetroSystemLabels::Label(RetroSystemTableService::Table(), "snes"));
    CHECK(second->Field()->Text() == RetroSystemLabels::Label(RetroSystemTableService::Table(), "nes"));

    // Choosing through an element row writes that element.
    first->OpenPicker();
    REQUIRE(first->Picker() != nullptr);
    REQUIRE(first->Picker()->SelectId("gba"));
    first->Picker()->Close(GDEDialogResult::Ok);
    f.Settle();
    CHECK(f.Text("Scraper/Scraper Config/All Systems", "SpecificSystems").find("gba") != std::string::npos);
}
