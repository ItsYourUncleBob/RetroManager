// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "Commands/GDECommandRegistry.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Menus/GDEMenuModel.h"
#include "Support/TestLogCapture.h"
#include "Tree/GDEProjectTree.h"
#include "UiImportFixture.h"
#include "Views/RetroServiceCommands.h"
#include "Views/RetroSourceGameListCommands.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

namespace fs = std::filesystem;

std::string ReadAll(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

// Imports the games of the share folder, so that their ROMs are the source's.
void ImportGames(UiImportFixture& f)
{
    f.ui.editor->Selection().Clear();
    f.extensions->Services().ImportData();
    REQUIRE(f.WaitForJobs());
}

} // namespace

TEST_CASE("Write Gamelist To Source: the command is in the Collection menu and the context menu of a folder source only")
{
    UiImportFixture f;
    const GDECommand* command = f.ui.editor->Application().Commands().Find(RetroSourceGameListCommands::WriteGamelistToSourceId);
    REQUIRE(command != nullptr);
    CHECK(command->Label() == "Write Gamelist To Source");
    CHECK(command->IsEnabled());

    GDEMenuModel menu;
    f.extensions->BuildMenu("Collection", menu);
    CHECK(menu.IndexOfCommand(std::string(RetroSourceGameListCommands::WriteGamelistToSourceId)) >= 0);

    auto contextHas = [&](std::string_view path) {
        f.ui.Select(path);
        GDEMenuModel context;
        f.ui.editor->ProjectTree()->BuildMenu("ProjectTreeContext", context);
        return context.IndexOfCommand(std::string(RetroSourceGameListCommands::WriteGamelistToSourceId)) >= 0;
    };
    CHECK(contextHas("Games/Games Config/Share Folder"));
    CHECK_FALSE(contextHas("Games/Games Config/Test Image"));
}

TEST_CASE("Write Gamelist To Source: a disk-image source is refused with a reason")
{
    UiImportFixture f;
    f.ui.Select("Games/Games Config/Test Image");
    RetroSourceGameListCommands& commands = f.extensions->SourceGameLists();
    CHECK_FALSE(commands.CanWriteGamelistToSource());
    CHECK(commands.DisabledReason().find("disk image") != std::string::npos);
    CHECK_FALSE(f.ui.editor->Application().Commands().Find(RetroSourceGameListCommands::WriteGamelistToSourceId)->IsEnabled());
    commands.WriteGamelistToSource();
    f.ui.Settle();
    CHECK(commands.Question() == nullptr);
    // A folder source and the image together: the folder source is written.
    f.ui.Select("Games/Games Config/Share Folder");
    CHECK(commands.CanWriteGamelistToSource());
    CHECK(commands.DisabledReason().empty());
}

TEST_CASE("Write Gamelist To Source: it asks first, and No changes nothing")
{
    UiImportFixture f;
    ImportGames(f);
    const fs::path list = f.project.FilesRoot() / "share" / "roms" / "snes" / "gamelist.xml";
    const std::string before = ReadAll(list);
    REQUIRE_FALSE(before.empty());

    RetroSourceGameListCommands& commands = f.extensions->SourceGameLists();
    f.ui.editor->Selection().Clear();
    commands.WriteGamelistToSource();
    f.ui.Settle();
    REQUIRE(commands.Question() != nullptr);
    const std::string& question = commands.Question()->Message();
    CHECK(question.find("1 system (2 games)") != std::string::npos);
    CHECK(question.find("Share Folder") != std::string::npos);
    CHECK(question.find("roms") != std::string::npos);
    CHECK(question.find("replaced") != std::string::npos);
    CHECK_FALSE(f.ui.editor->Application().Commands().Find(RetroSourceGameListCommands::WriteGamelistToSourceId)->IsEnabled());
    commands.Question()->Close(GDEDialogResult::Cancel);
    f.ui.Settle();
    CHECK(commands.Question() == nullptr);
    CHECK_FALSE(commands.IsWriting());
    CHECK(ReadAll(list) == before);
    CHECK_FALSE(fs::exists(list.parent_path() / "gamelist.xml.bak"));
}

TEST_CASE("Write Gamelist To Source: Yes writes the list, keeps the first original, reports, and leaves the project unchanged")
{
    UiImportFixture f;
    ImportGames(f);
    const fs::path list = f.project.FilesRoot() / "share" / "roms" / "snes" / "gamelist.xml";
    const std::string original = ReadAll(list);
    const bool modifiedBefore = f.ui.editor->Documents().IsModified();
    const std::size_t undoBefore = f.ui.editor->Stack().Position();

    TestLogCapture log;
    RetroSourceGameListCommands& commands = f.extensions->SourceGameLists();
    f.ui.Select("Games/Games Config/Share Folder");
    commands.WriteGamelistToSource();
    f.ui.Settle();
    REQUIRE(commands.Question() != nullptr);
    commands.Question()->Close(GDEDialogResult::Yes);
    f.ui.Settle();
    REQUIRE(f.WaitForJobs());
    CHECK_FALSE(commands.IsWriting());

    CHECK(ReadAll(list.parent_path() / "gamelist.xml.bak") == original);
    const std::string written = ReadAll(list);
    CHECK(written.find("Folder Quest") != std::string::npos);
    CHECK(written.find("<path>./Folder Quest.sfc</path>") != std::string::npos);
    CHECK(log.Count(LogLevel::Info, "Write Gamelist To Source: 1 written (2 games), 0 skipped") == 1);
    CHECK(log.Count(LogLevel::Info, "Share Folder / snes: 2 games written to ") == 1);
    CHECK(log.Count(LogLevel::Info, "backup made (gamelist.xml.bak)") == 1);
    CHECK(f.ui.editor->Documents().IsModified() == modifiedBefore);
    CHECK(f.ui.editor->Stack().Position() == undoBefore);

    // A second run keeps the first backup.
    f.ui.Select("Games/Games Config/Share Folder");
    commands.WriteGamelistToSource();
    f.ui.Settle();
    REQUIRE(commands.Question() != nullptr);
    commands.Question()->Close(GDEDialogResult::Yes);
    f.ui.Settle();
    REQUIRE(f.WaitForJobs());
    CHECK(ReadAll(list.parent_path() / "gamelist.xml.bak") == original);
    CHECK(log.Count(LogLevel::Info, "backup kept (gamelist.xml.bak was there already)") == 1);
}

TEST_CASE("Write Gamelist To Source: a system folder that is gone is reported as skipped and not created")
{
    UiImportFixture f;
    ImportGames(f);
    const fs::path folder = f.project.FilesRoot() / "share" / "roms" / "snes";
    fs::remove_all(folder);
    TestLogCapture log;
    RetroSourceGameListCommands& commands = f.extensions->SourceGameLists();
    f.ui.editor->Selection().Clear();
    commands.WriteGamelistToSource();
    f.ui.Settle();
    REQUIRE(commands.Question() != nullptr);
    commands.Question()->Close(GDEDialogResult::Yes);
    f.ui.Settle();
    REQUIRE(f.WaitForJobs());
    CHECK(log.Count(LogLevel::Warning, "skipped: Share Folder / snes: the system folder does not exist") == 1);
    CHECK_FALSE(fs::exists(folder));
}
