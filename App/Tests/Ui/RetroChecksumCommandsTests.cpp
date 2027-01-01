// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "Commands/GDECommandRegistry.h"
#include "Data/Games/RetroFolderSource.h"
#include "Menus/GDEMenuModel.h"
#include "Tree/GDEProjectTree.h"
#include "UiImportFixture.h"
#include "Views/RetroChecksumCommands.h"
#include "Views/RetroChecksumPreviewDialog.h"
#include "Views/RetroServiceCommands.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDECheckBox.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

constexpr const char* ShareItem = "Games/Games Config/Share Folder";
constexpr const char* ImageItem = "Games/Games Config/Test Image";

std::string ReadList(const UiImportFixture& f)
{
    std::ifstream stream(f.project.FilesRoot() / "share" / "roms" / "snes" / "gamelist.xml", std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
}

bool Enabled(UiImportFixture& f)
{
    return f.ui.editor->Application().Commands().Find(RetroChecksumCommands::WriteChecksumsId)->IsEnabled();
}

bool InContextMenu(UiImportFixture& f, const char* path)
{
    f.ui.Select(path);
    GDEMenuModel menu;
    f.ui.editor->ProjectTree()->BuildMenu("ProjectTreeContext", menu);
    return menu.IndexOfCommand(std::string(RetroChecksumCommands::WriteChecksumsId)) >= 0;
}

} // namespace

TEST_CASE("Write Missing Checksums is in the menu and enabled for exactly one selected source")
{
    UiImportFixture f;
    GDEMenuModel menu;
    f.extensions->BuildMenu("Collection", menu);
    const int at = menu.IndexOfCommand(std::string(RetroChecksumCommands::WriteChecksumsId));
    CHECK(at >= 0);
    CHECK(menu.IndexOfCommand(std::string(RetroServiceCommands::HashGamesId)) == at + 1);

    f.ui.editor->Selection().Clear();
    CHECK_FALSE(Enabled(f));
    f.ui.Select("Games/Systems/snes");
    CHECK_FALSE(Enabled(f));
    f.ui.Select(ShareItem);
    CHECK(Enabled(f));
    f.ui.editor->Selection().Set({&f.ui.Find(ShareItem), &f.ui.Find(ImageItem)});
    CHECK_FALSE(Enabled(f));
    CHECK(InContextMenu(f, ShareItem));
    CHECK(InContextMenu(f, ImageItem));
    CHECK_FALSE(InContextMenu(f, "Games/Systems/snes"));
}

TEST_CASE("Write Missing Checksums shows a preview, writes on Write and nothing on Cancel")
{
    UiImportFixture f;
    const std::string before = ReadList(f);
    f.ui.Select(ShareItem);
    f.extensions->Checksums().WriteChecksums();
    REQUIRE(f.WaitForJobs());
    RetroChecksumPreviewDialog* preview = f.extensions->Checksums().Preview();
    REQUIRE(preview != nullptr);
    CHECK_FALSE(Enabled(f));
    REQUIRE(preview->Rows().size() == 1);
    CHECK(preview->Rows()[0].folderName == "snes");
    CHECK(preview->Rows()[0].games == 2);
    CHECK(preview->Rows()[0].toFill == 2);
    CHECK(preview->Rows()[0].leftOut == 0);
    CHECK(preview->DefaultButton() == preview->CancelButton());
    preview->Rows()[0].box->SetChecked(false);
    CHECK_FALSE(preview->WriteButton()->IsEnabled());
    preview->Close(GDEDialogResult::Cancel);
    f.Pump();
    CHECK(f.extensions->Checksums().Preview() == nullptr);
    CHECK(ReadList(f) == before);

    f.extensions->Checksums().WriteChecksums();
    REQUIRE(f.WaitForJobs());
    REQUIRE(f.extensions->Checksums().Preview() != nullptr);
    f.extensions->Checksums().Preview()->Close(GDEDialogResult::Ok);
    f.Pump();
    REQUIRE(f.WaitForJobs());
    CHECK(ReadList(f).find("<md5>") != std::string::npos);
    CHECK(ReadList(f).find("<crc32>") != std::string::npos);

    // Nothing left: a message instead of a preview.
    f.extensions->Checksums().WriteChecksums();
    REQUIRE(f.WaitForJobs());
    CHECK(f.extensions->Checksums().Preview() == nullptr);
    REQUIRE(f.extensions->Checksums().Message() != nullptr);
    CHECK(f.extensions->Checksums().MessageText().starts_with("Nothing to fill"));
}

TEST_CASE("Write Missing Checksums refuses a protected source and a disk image with a message")
{
    UiImportFixture f;
    const std::string before = ReadList(f);
    dynamic_cast<RetroFolderSource&>(f.ui.Find(ShareItem)).SetNeverWriteIntoSource(true);
    f.ui.Select(ShareItem);
    f.extensions->Checksums().WriteChecksums();
    CHECK_FALSE(f.extensions->Services().Jobs().IsBusy());
    REQUIRE(f.extensions->Checksums().Message() != nullptr);
    CHECK(f.extensions->Checksums().MessageText().find("NeverWriteIntoSource") != std::string::npos);
    f.extensions->Checksums().Message()->Close(GDEDialogResult::Close);
    f.Pump();

    f.ui.Select(ImageItem);
    f.extensions->Checksums().WriteChecksums();
    CHECK_FALSE(f.extensions->Services().Jobs().IsBusy());
    REQUIRE(f.extensions->Checksums().Message() != nullptr);
    CHECK(f.extensions->Checksums().MessageText().find("disk image") != std::string::npos);
    CHECK(ReadList(f) == before);
}
