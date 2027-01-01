// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

#include "Bios/MameDependencyReader.h"
#include "Data/Games/GamesConfig.h"
#include "Export/ExportFileTimes.h"
#include "Export/ExportManifest.h"
#include "Export/ExportPlanBuilder.h"
#include "Export/ExportService.h"
#include "Export/ExportSnapshotBuilder.h"
#include "Support/TestBytes.h"
#include "Support/TestExportProject.h"
#include "Support/TestImageFixture.h"
#include "Support/TestShareTree.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

namespace
{

constexpr std::int64_t BaseTime = 1700000000;

TestListEntry Entry(const std::string& file, const std::string& name)
{
    TestListEntry entry;
    entry.path = "./" + file;
    entry.name = name;
    return entry;
}

// made-up lists in the shape of bios/readme.txt (headings are names Batocera uses, the files and hashes are invented)
const std::string Readme =
    "Nintendo Gameboy Advance:\n"
    "0123456789abcdef0123456789abcdef bios/example_gba.bin\n"
    "89abcdef0123456789abcdef01234567 bios/example_gba.bin\n"
    " bios/example/optional_file.rom\n"
    " bios/example/not_anywhere.rom\n"
    "\n"
    "PS2:\n"
    "00112233445566778899aabbccddeeff bios/example_ps2.bin\n"
    "\n"
    "PSX:\n"
    "00112233445566778899aabbccddee00 bios/example_psx.bin\n"
    "\n"
    "Unknown Machine Of Nobody:\n"
    " bios/example_nobody.bin\n";

std::vector<const ExportRunPlanItem*> BiosItems(const ExportRunPlan& plan)
{
    std::vector<const ExportRunPlanItem*> items;
    for (const ExportRunPlanItem& item : plan.items)
    {
        if (item.role == ExportFileRole::Bios)
            items.push_back(&item);
    }
    return items;
}

const ExportRunPlanItem* BiosItem(const ExportRunPlan& plan, const std::string& path)
{
    for (const ExportRunPlanItem& item : plan.items)
    {
        if (item.path == path && item.role == ExportFileRole::Bios)
            return &item;
    }
    return nullptr;
}

bool HasProblem(const ExportRunPlan& plan, const std::string& part)
{
    for (const ExportProblem& problem : plan.problems)
    {
        if (problem.Text().find(part) != std::string::npos)
            return true;
    }
    return false;
}

void WriteShareFile(TestExportProject& t, const std::string& source, const std::string& relative, const std::string& text)
{
    TestImportProject::WriteFile(t.Project().FilesRoot() / source / relative, text);
}

// A project with games for gba, ps2 and snes (psx has a list entry and no games), a source "main" for ROMs and a BIOS source "share" that
// has the list and some of the files.
struct Scenario
{
    explicit Scenario(const std::string& name, bool withList = true) : t(name)
    {
        t.AddFolderSource("main");
        const fs::path root = t.Project().FilesRoot() / "main";
        TestImportProject::WriteGameList(root, "gba", {Entry("Advance.gba", "Example Advance")});
        TestImportProject::WriteGameList(root, "ps2", {Entry("Racer.iso", "Example Racer")});
        TestImportProject::WriteGameList(root, "snes", {Entry("Quest.sfc", "Example Quest")});
        t.WriteSourceFile("main", "gba", "Advance.gba", "advance rom", BaseTime);
        t.WriteSourceFile("main", "ps2", "Racer.iso", "racer rom", BaseTime);
        t.WriteSourceFile("main", "snes", "Quest.sfc", "quest rom", BaseTime);
        for (const char* system : {"gba", "ps2", "snes", "psx"})
            t.Project().AddSystem(system);
        share = t.Project().AddFolder("share", "files/share", false, false);
        share->SetUseForBios(true);
        if (withList)
        {
            WriteShareFile(t, "share", "bios/readme.txt", Readme);
            WriteShareFile(t, "share", "bios/example_gba.bin", "gba bios");
            WriteShareFile(t, "share", "bios/example/optional_file.rom", "optional");
            WriteShareFile(t, "share", "bios/example_ps2.bin", "ps2 bios");
            WriteShareFile(t, "share", "bios/example_psx.bin", "psx bios");
        }
        t.ImportAll();
        dest = t.AddDestination("a");
        root_ = t.DestinationRoot("a");
    }

    const fs::path& Root() const { return root_; }
    std::string Text(const std::string& relative) const { return TestExportProject::ReadText(root_ / relative); }

    TestExportProject t;
    RetroFolderSource* share = nullptr;
    Destination* dest = nullptr;

private:
    fs::path root_;
};

} // namespace

TEST_CASE("console BIOS: the files the list names for the exported systems are copied from the BIOS source, not those of systems without games")
{
    Scenario s("BiosConsole");
    const ExportRunPlan plan = s.t.Plan(s.dest);
    CHECK(BiosItems(plan).size() == 3);
    const ExportRunResult result = ExportService::Execute(plan);
    CHECK_FALSE(result.failed);
    CHECK(s.Text("bios/example_gba.bin") == "gba bios");
    CHECK(s.Text("bios/example/optional_file.rom") == "optional");
    CHECK(s.Text("bios/example_ps2.bin") == "ps2 bios");
    // psx has a list entry and no included game; the readme itself and the heading nobody maps are not exported
    CHECK(s.Text("bios/example_psx.bin") == "<missing>");
    CHECK(s.Text("bios/readme.txt") == "<missing>");
    CHECK(s.Text("bios/example_nobody.bin") == "<missing>");
    const auto manifest = ExportManifest::Load(s.Root());
    REQUIRE(manifest.has_value());
    CHECK(manifest->Find("bios/example_gba.bin")->role == ExportFileRole::Bios);
    CHECK(manifest->Find("bios/example_gba.bin")->origin.sourceName == "share");
    CHECK(manifest->Find("bios/example_gba.bin")->origin.sharePath == "/bios/example_gba.bin");
}

bool HasKind(const ExportRunPlan& plan, ExportProblemKind kind)
{
    for (const ExportProblem& problem : plan.problems)
    {
        if (problem.kind == kind)
            return true;
    }
    return false;
}

TEST_CASE("console BIOS: a listed file in no source is normal and says nothing; each system with a list entry gets a count for the Output panel")
{
    Scenario s("BiosConsoleMissing");
    const ExportRunPlan plan = s.t.Plan(s.dest);
    CHECK_FALSE(HasProblem(plan, "BIOS file not in any source"));
    CHECK_FALSE(HasProblem(plan, "MD5"));
    // snes has no heading in the list: nothing is said about it, anywhere
    CHECK_FALSE(HasProblem(plan, "no BIOS list entry"));
    CHECK_FALSE(HasKind(plan, ExportProblemKind::MissingBios));
    REQUIRE(plan.biosCounts.size() == 2);
    CHECK(plan.biosCounts[0].Text() == "gba: 2 of 3 listed BIOS files found");
    CHECK(plan.biosCounts[1].Text() == "ps2: 1 of 1 listed BIOS files found");
    // a file whose content does not match the listed hashes is copied all the same
    CHECK(BiosItem(plan, "bios/example_gba.bin") != nullptr);
    // a console BIOS file belongs to the system the list gave it under, and to no game
    CHECK(BiosItem(plan, "bios/example_gba.bin")->system == "gba");
    CHECK(BiosItem(plan, "bios/example_gba.bin")->game.empty());
    CHECK(BiosItem(plan, "bios/example_ps2.bin")->system == "ps2");
    CHECK_FALSE(ExportService::Execute(plan).failed);
}

TEST_CASE("console BIOS: a system whose list entry has files and none of them is in a source is one Missing BIOS problem")
{
    Scenario s("BiosConsoleNone");
    WriteShareFile(s.t, "share", "bios/readme.txt", "PS2:\n bios/nothing_here.bin\n bios/nothing_there.bin\n bios/third.bin\n\nGBA:\n bios/example_gba.bin\n");
    const ExportRunPlan plan = s.t.Plan(s.dest);
    std::size_t missing = 0;
    for (const ExportProblem& problem : plan.problems)
    {
        if (problem.kind != ExportProblemKind::MissingBios)
            continue;
        ++missing;
        CHECK(problem.system == "ps2");
        CHECK(problem.message.find("none of its 3 listed BIOS files") != std::string::npos);
        CHECK(problem.message.find("bios/nothing_here.bin, bios/nothing_there.bin") != std::string::npos);
    }
    CHECK(missing == 1);
    CHECK(plan.biosCounts.size() == 2);
    CHECK(BiosItem(plan, "bios/example_gba.bin") != nullptr);
}

TEST_CASE("console BIOS: a list without any heading, or naming no exported system, says nothing")
{
    Scenario s("BiosNoHeadings");
    WriteShareFile(s.t, "share", "bios/readme.txt", "just a few words that name no system and no file\n");
    const ExportRunPlan plan = s.t.Plan(s.dest);
    CHECK_FALSE(HasProblem(plan, "no BIOS list entry"));
    CHECK(BiosItems(plan).empty());
    CHECK(plan.biosCounts.empty());

    Scenario other("BiosOnlyUnknown");
    WriteShareFile(other.t, "share", "bios/readme.txt", Readme.substr(Readme.find("Unknown Machine")));
    const ExportRunPlan unknown = other.t.Plan(other.dest);
    CHECK_FALSE(HasProblem(unknown, "no BIOS list entry"));
    CHECK_FALSE(HasKind(unknown, ExportProblemKind::MissingBios));
    CHECK(unknown.biosCounts.empty());
}

TEST_CASE("console BIOS: no list at all is one warning and the export still succeeds")
{
    Scenario s("BiosNoList", false);
    const ExportRunPlan plan = s.t.Plan(s.dest);
    CHECK(BiosItems(plan).empty());
    CHECK(HasProblem(plan, "no BIOS list found in the sources marked for BIOS; console BIOS files were not exported"));
    const ExportRunResult result = ExportService::Execute(plan);
    CHECK_FALSE(result.failed);
    CHECK(s.Text("roms/gba/Advance.gba") == "advance rom");

    // no source marked for BIOS: a warning that says so
    Scenario none("BiosNoSource");
    none.share->SetUseForBios(false);
    CHECK(HasProblem(none.t.Plan(none.dest), "no source is marked for BIOS files"));
}

TEST_CASE("console BIOS: ExportBios off exports no BIOS files and reads no list")
{
    Scenario s("BiosOff");
    s.dest->SetExportBios(false);
    const ExportRunPlan plan = s.t.Plan(s.dest);
    CHECK(BiosItems(plan).empty());
    CHECK_FALSE(HasProblem(plan, "BIOS"));
    CHECK_FALSE(ExportService::Execute(plan).failed);
    CHECK(s.Text("bios/example_gba.bin") == "<missing>");
    // metadata only and game lists only do not take BIOS files either
    s.dest->SetExportBios(true);
    CHECK(BiosItems(s.t.Plan(s.dest, ExportMode::MetadataOnly)).empty());
    CHECK(BiosItems(s.t.Plan(s.dest, ExportMode::GamelistsOnly)).empty());
    CHECK(BiosItems(s.t.Plan(s.dest, ExportMode::Everything)).size() == 3);
}

TEST_CASE("console BIOS: a second export copies nothing; a file no longer listed is removed, an unknown file of the device stays")
{
    Scenario s("BiosSecond");
    REQUIRE_FALSE(s.t.Export(s.dest).failed);
    // the device's own BIOS file, not in the manifest
    TestImportProject::WriteFile(s.Root() / "bios/device_own.bin", "the device's own");
    const ExportRunPlan again = s.t.Plan(s.dest);
    CHECK(again.IsEmpty());
    const ExportRunResult second = s.t.Export(s.dest);
    CHECK(second.added == 0);
    CHECK(second.replaced == 0);
    CHECK(second.removed == 0);

    // the list drops the gba file and the optional one
    WriteShareFile(s.t, "share", "bios/readme.txt", "PS2:\n 00112233445566778899aabbccddeeff bios/example_ps2.bin\n");
    const ExportRunPlan removal = s.t.Plan(s.dest);
    CHECK(removal.removed == 2);
    REQUIRE(BiosItem(removal, "bios/example_gba.bin") != nullptr);
    CHECK(BiosItem(removal, "bios/example_gba.bin")->action == ExportAction::Remove);
    const ExportRunResult third = ExportService::Execute(removal);
    CHECK_FALSE(third.failed);
    CHECK(s.Text("bios/example_gba.bin") == "<missing>");
    CHECK(s.Text("bios/example/optional_file.rom") == "<missing>");
    CHECK(s.Text("bios/example_ps2.bin") == "ps2 bios");
    CHECK(s.Text("bios/device_own.bin") == "the device's own");
}

TEST_CASE("console BIOS: a file the device already has and RetroManager did not write is never replaced")
{
    Scenario s("BiosConflict");
    TestImportProject::WriteFile(s.Root() / "bios/example_gba.bin", "the device's version");
    const ExportRunPlan plan = s.t.Plan(s.dest);
    REQUIRE(BiosItem(plan, "bios/example_gba.bin") != nullptr);
    CHECK(BiosItem(plan, "bios/example_gba.bin")->action == ExportAction::Conflict);
    CHECK_FALSE(ExportService::Execute(plan).failed);
    CHECK(s.Text("bios/example_gba.bin") == "the device's version");
}

TEST_CASE("console BIOS: with several sources the first list that has a heading wins and a file is taken from the first source that has it")
{
    Scenario s("BiosSources");
    // a second BIOS source: its list repeats the gba heading with another file and adds a heading; it has the gba file the first lacks
    RetroFolderSource* second = s.t.Project().AddFolder("second", "files/second", false, false);
    second->SetUseForBios(true);
    WriteShareFile(s.t, "second", "bios/readme.txt", "Nintendo Gameboy Advance:\n bios/only_in_second_list.bin\n\nPS2:\n 00112233445566778899aabbccddeeff bios/example_ps2.bin\n");
    WriteShareFile(s.t, "second", "bios/example_ps2.bin", "ps2 bios from the second source");
    WriteShareFile(s.t, "second", "bios/example/not_anywhere.rom", "found in the second source");
    WriteShareFile(s.t, "second", "bios/only_in_second_list.bin", "never wanted: the first list owns the heading");
    const ExportRunPlan plan = s.t.Plan(s.dest);
    // the first source's list owns both headings; its file wins where both have it; the second source supplies what the first lacks
    CHECK(BiosItem(plan, "bios/only_in_second_list.bin") == nullptr);
    REQUIRE(BiosItem(plan, "bios/example_ps2.bin") != nullptr);
    CHECK(BiosItem(plan, "bios/example_ps2.bin")->origin.sourceName == "share");
    REQUIRE(BiosItem(plan, "bios/example/not_anywhere.rom") != nullptr);
    CHECK(BiosItem(plan, "bios/example/not_anywhere.rom")->origin.sourceName == "second");
    CHECK_FALSE(HasProblem(plan, "not in any source"));

    // a heading only the second list has is used
    WriteShareFile(s.t, "second", "bios/readme.txt", "SNES:\n bios/snes_extra.bin\n");
    WriteShareFile(s.t, "second", "bios/snes_extra.bin", "snes extra");
    const ExportRunPlan merged = s.t.Plan(s.dest);
    REQUIRE(BiosItem(merged, "bios/snes_extra.bin") != nullptr);
    CHECK(BiosItem(merged, "bios/snes_extra.bin")->origin.sourceName == "second");
}

TEST_CASE("console BIOS: the list and the files can be in a disk image, and headings match a system's display name or id")
{
    TestShareTree tree = TestShareTree::Games();
    tree.AddFile("/bios/readme.txt", TestBytes::FromText("Super Example Console:\n bios/in_image.bin\n\nsnes:\n bios/by_id.bin\n"));
    tree.AddFile("/bios/in_image.bin", TestBytes::FromText("from the image"));
    tree.AddFile("/bios/by_id.bin", TestBytes::FromText("by id"));
    TestImageFixture image("BiosImage", 1024, tree);
    Scenario s("BiosFromImage", false);
    RetroImageSource* source = s.t.Project().AddImage("image", image.ImagePath().string(), false, false);
    source->SetUseForBios(true);
    const ExportRunPlan plan = s.t.Plan(s.dest);
    // "snes" is its id; "Super Example Console" is nobody's name here
    REQUIRE(BiosItem(plan, "bios/by_id.bin") != nullptr);
    CHECK(BiosItem(plan, "bios/by_id.bin")->origin.sourceName == "image");
    CHECK(BiosItem(plan, "bios/in_image.bin") == nullptr);
    const ExportRunResult result = ExportService::Execute(plan);
    CHECK_FALSE(result.failed);
    CHECK(s.Text("bios/by_id.bin") == "by id");
}

namespace
{

// A made-up -listxml for the arcade tests.
const std::string ArcadeList = R"(<?xml version="1.0"?>
<mame build="made up">
	<machine name="biosz" isbios="yes"><rom name="z.rom" size="1" crc="00000001"/><disk name="zdisk" sha1="0000000000000000000000000000000000000001"/></machine>
	<machine name="parenty" romof="biosz"><rom name="y.rom" size="1" crc="00000002"/><disk name="ydisk" sha1="0000000000000000000000000000000000000002"/></machine>
	<machine name="clonex" cloneof="parenty" romof="parenty"><rom name="x.rom" merge="y.rom" size="1" crc="00000002"/><device_ref name="devrom"/><device_ref name="devnone"/></machine>
	<machine name="devrom" isdevice="yes"><rom name="d.rom" size="1" crc="00000003"/></machine>
	<machine name="devnone" isdevice="yes"/>
	<machine name="neogeo" isbios="yes"><rom name="n.rom" size="1" crc="00000004"/></machine>
	<machine name="mslug" romof="neogeo"><rom name="m.rom" size="1" crc="00000005"/><device_ref name="devrom"/></machine>
</mame>
)";

// mame and neogeo systems with one game each; sources: "main" (ROMs: the games and the parent set), "share" (BIOS: the BIOS sets and the CHD
// folder of the BIOS set) and "extra" (ROMs: the device set in a sub folder of the system).
struct ArcadeScenario
{
    explicit ArcadeScenario(const std::string& name, bool withSetting = true) : t(name)
    {
        t.AddFolderSource("main");
        const fs::path root = t.Project().FilesRoot() / "main";
        TestImportProject::WriteGameList(root, "mame", {Entry("clonex.zip", "Example Clone")});
        TestImportProject::WriteGameList(root, "neogeo", {Entry("mslug.zip", "Example Slug")});
        t.WriteSourceFile("main", "mame", "clonex.zip", "clonex rom", BaseTime);
        t.WriteSourceFile("main", "mame", "parenty.zip", "parent set", BaseTime);
        t.WriteSourceFile("main", "mame", "parenty/ydisk.chd", "the parent's disk: not a BIOS set, not copied", BaseTime);
        t.WriteSourceFile("main", "neogeo", "mslug.zip", "mslug rom", BaseTime);
        t.Project().AddSystem("mame");
        t.Project().AddSystem("neogeo");
        share = t.Project().AddFolder("share", "files/share", false, false);
        share->SetUseForBios(true);
        WriteShareFile(t, "share", "bios/mame/biosz.zip", "bios set z");
        WriteShareFile(t, "share", "bios/mame/biosz/zdisk.chd", "bios disk");
        WriteShareFile(t, "share", "bios/mame/biosz/sub/more.bin", "more of the disk folder");
        WriteShareFile(t, "share", "bios/fbneo/neogeo.zip", "neogeo bios set");
        t.AddFolderSource("extra");
        t.WriteSourceFile("extra", "mame", "sub/devrom.zip", "device set found by the folder index", BaseTime);
        t.ImportAll();
        dest = t.AddDestination("a");
        root_ = t.DestinationRoot("a");
        if (withSetting)
            SetListPath((t.Project().Root() / "mame.xml").generic_string());
        TestImportProject::WriteFile(t.Project().Root() / "mame.xml", ArcadeList);
        MameDependencyReader::ClearCache();
    }

    ~ArcadeScenario() { MameDependencyReader::ClearCache(); }

    void SetListPath(const std::string& path)
    {
        for (GDObject* object : t.Project().Document().Root()->Subtree())
        {
            if (auto* config = dynamic_cast<GamesConfig*>(object))
                config->SetMameListXmlPath(path);
        }
    }

    const fs::path& Root() const { return root_; }
    std::string Text(const std::string& relative) const { return TestExportProject::ReadText(root_ / relative); }

    TestExportProject t;
    RetroFolderSource* share = nullptr;
    Destination* dest = nullptr;

private:
    fs::path root_;
};

} // namespace

TEST_CASE("arcade: the parent, BIOS and device sets of mame games go to bios/mame, those of fbneo and neogeo games (no devices) to bios/fbneo")
{
    ArcadeScenario s("BiosArcade");
    const ExportRunPlan plan = s.t.Plan(s.dest);
    CHECK_FALSE(HasProblem(plan, "not in any source"));
    const ExportRunResult result = ExportService::Execute(plan);
    CHECK_FALSE(result.failed);
    // the parent set was found in the system's folder of the ROM source (the index), the BIOS set in the BIOS source's bios/mame
    CHECK(s.Text("bios/mame/parenty.zip") == "parent set");
    CHECK(s.Text("bios/mame/biosz.zip") == "bios set z");
    // the device set in a sub folder of another source (the index of a second source)
    CHECK(s.Text("bios/mame/devrom.zip") == "device set found by the folder index");
    // an arcade dependency set belongs to the system of the game that needs it, and is named by its set
    for (const ExportRunPlanItem& item : plan.items)
    {
        if (item.path == "bios/mame/devrom.zip")
        {
            CHECK(item.system == "mame");
            CHECK(item.game == "devrom");
        }
    }
    // only a BIOS set's CHD folder is copied, whole
    CHECK(s.Text("bios/mame/biosz/zdisk.chd") == "bios disk");
    CHECK(s.Text("bios/mame/biosz/sub/more.bin") == "more of the disk folder");
    CHECK_FALSE(fs::exists(s.Root() / "bios/mame/parenty"));
    // neogeo: its BIOS set from bios/fbneo, and no device set (devices are for mame only)
    CHECK(s.Text("bios/fbneo/neogeo.zip") == "neogeo bios set");
    CHECK_FALSE(fs::exists(s.Root() / "bios/fbneo/devrom.zip"));
    CHECK(s.Text("roms/mame/clonex.zip") == "clonex rom");
    // a second export changes nothing
    CHECK(s.t.Plan(s.dest).IsEmpty());
}

TEST_CASE("arcade: a ticked hack of a source of extra games takes its parent set from the first ROM source")
{
    TestExportProject t("BiosExtraHack");
    t.AddFolderSource("main");
    TestImportProject::WriteGameList(t.Project().FilesRoot() / "main", "fbneo", {Entry("origx.zip", "Example Original")});
    t.WriteSourceFile("main", "fbneo", "origx.zip", "parent set", BaseTime);
    RetroFolderSource* hacks = t.Project().AddFolder("hacks", "files/hacks", true, true);
    hacks->SetNewGamesNotIncluded(true);
    t.WriteSourceFile("hacks", "fbneo", "origxh.zip", "hack set", BaseTime);
    t.Project().AddSystem("fbneo");
    TestImportProject::WriteFile(t.Project().Root() / "mame.xml", R"(<?xml version="1.0"?>
<mame build="made up">
	<machine name="origx"><rom name="y.rom" size="1" crc="00000002"/></machine>
	<machine name="origxh" cloneof="origx" romof="origx"><rom name="x.rom" size="1" crc="00000001"/></machine>
</mame>
)");
    for (GDObject* object : t.Project().Document().Root()->Subtree())
    {
        if (auto* config = dynamic_cast<GamesConfig*>(object))
            config->SetMameListXmlPath((t.Project().Root() / "mame.xml").generic_string());
    }
    MameDependencyReader::ClearCache();
    t.ImportAll();
    RetroGame* original = t.Project().Game("fbneo", "Example Original");
    RetroGame* hack = t.Project().Game("fbneo", "origxh");
    REQUIRE(original != nullptr);
    REQUIRE(hack != nullptr);
    CHECK_FALSE(hack->IsIncluded());
    // The user wants the hack and not the original.
    hack->SetIsIncluded(true);
    original->SetIsIncluded(false);

    Destination* dest = t.AddDestination("a");
    const ExportRunPlan plan = t.Plan(dest);
    CHECK_FALSE(HasProblem(plan, "not in any source"));
    const ExportRunPlanItem* parent = BiosItem(plan, "bios/fbneo/origx.zip");
    REQUIRE(parent != nullptr);
    CHECK(parent->origin.sourceName == "main");
    CHECK_FALSE(ExportService::Execute(plan).failed);
    CHECK(TestExportProject::ReadText(t.DestinationRoot("a") / "bios/fbneo/origx.zip") == "parent set");
    CHECK(TestExportProject::ReadText(t.DestinationRoot("a") / "roms/fbneo/origxh.zip") == "hack set");
    CHECK_FALSE(fs::exists(t.DestinationRoot("a") / "roms/fbneo/origx.zip"));
    MameDependencyReader::ClearCache();
}

TEST_CASE("arcade: without the setting, or with a file that cannot be used, games are exported without dependency sets and one warning says so")
{
    ArcadeScenario none("BiosArcadeNone", false);
    const ExportRunPlan plan = none.t.Plan(none.dest);
    CHECK(HasProblem(plan, "MameListXmlPath is not set"));
    CHECK(BiosItems(plan).empty());
    CHECK_FALSE(ExportService::Execute(plan).failed);
    CHECK(none.Text("roms/mame/clonex.zip") == "clonex rom");
    CHECK_FALSE(fs::exists(none.Root() / "bios/mame"));

    ArcadeScenario broken("BiosArcadeBroken");
    broken.SetListPath((broken.t.Project().Root() / "nothing.xml").generic_string());
    const ExportRunPlan brokenPlan = broken.t.Plan(broken.dest);
    CHECK(HasProblem(brokenPlan, "cannot be used"));
    CHECK(BiosItems(brokenPlan).empty());
    TestImportProject::WriteFile(broken.t.Project().Root() / "other.xml", "<gameList><game/></gameList>");
    broken.SetListPath((broken.t.Project().Root() / "other.xml").generic_string());
    CHECK(HasProblem(broken.t.Plan(broken.dest), "not a MAME list"));
    CHECK_FALSE(ExportService::Execute(broken.t.Plan(broken.dest)).failed);
}

TEST_CASE("arcade: a dependency set no source has is counted and listed once")
{
    ArcadeScenario s("BiosArcadeMissing");
    fs::remove(s.t.Project().FilesRoot() / "extra/roms/mame/sub/devrom.zip");
    const ExportRunPlan plan = s.t.Plan(s.dest);
    bool found = false;
    for (const ExportProblem& problem : plan.problems)
    {
        if (problem.kind == ExportProblemKind::MissingBios && problem.message.find("'devrom' is in no source") != std::string::npos)
        {
            found = true;
            CHECK(problem.system == "mame");
            CHECK(problem.game == "Example Clone");
            CHECK(problem.message.find("needed by 1 game(s)") != std::string::npos);
        }
    }
    CHECK(found);
    CHECK(BiosItem(plan, "bios/mame/devrom.zip") == nullptr);
    CHECK(BiosItem(plan, "bios/mame/parenty.zip") != nullptr);
    CHECK_FALSE(ExportService::Execute(plan).failed);
}

TEST_CASE("a plan cancelled while the sources are read gives no plan, and one that is not cancelled gives the same plan as the service")
{
    Scenario s("BiosPlanCancel");
    ExportRequest request = s.t.Request(s.dest);
    const std::expected<ExportSnapshot, Error> snapshot = ExportSnapshotBuilder::Build(s.t.Project().Document(), request, s.t.Project().Table());
    REQUIRE(snapshot.has_value());
    std::atomic<bool> cancel{true};
    const std::expected<ExportRunPlan, Error> cancelled = ExportPlanBuilder::Build(*snapshot, {}, &cancel);
    REQUIRE_FALSE(cancelled.has_value());
    CHECK(cancelled.error().Message().find("cancelled") != std::string::npos);
    cancel = false;
    const std::expected<ExportRunPlan, Error> plan = ExportPlanBuilder::Build(*snapshot, {}, &cancel);
    REQUIRE(plan.has_value());
    CHECK(BiosItems(*plan).size() == 3);
    // nothing was written by planning
    CHECK_FALSE(fs::exists(s.Root() / ".retromanager"));
}
