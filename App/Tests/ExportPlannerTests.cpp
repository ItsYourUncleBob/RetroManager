// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "Export/ExportPlanner.h"
#include "Support/TestMemoryDestination.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

constexpr std::int64_t BaseTime = 1700000000;

// One system "snes" with `count` games; each has a ROM and an image in a made-up source.
struct Scenario
{
    explicit Scenario(int count)
    {
        ImportSourceInfo source;
        source.name = "Source";
        source.id = GenericData::UniqueId::Generate();
        source.useForRoms = true;
        source.useForMetaData = true;
        snapshot.sources.push_back(source);
        snapshot.destination.root = "D:/Example/share";
        ExportSystemSnapshot system;
        system.folderName = "snes";
        wantedSystem.folderName = "snes";
        for (int i = 0; i < count; ++i)
        {
            ExportGameSnapshot game;
            game.values.name = "Game " + std::to_string(i);
            game.values.romPath = "./G" + std::to_string(i) + ".sfc";
            game.values.description = "A made-up game.";
            system.games.push_back(std::move(game));
            ExportGameWanted wanted;
            wanted.romFound = true;
            wanted.romPath = system.games.back().values.romPath;
            wanted.media.emplace_back("image", "./media/images/G" + std::to_string(i) + ".png");
            wantedSystem.games.push_back(wanted);
            wantedSystem.files.push_back(File("roms/snes/G" + std::to_string(i) + ".sfc", ExportFileRole::Rom, 100 + static_cast<std::uint64_t>(i)));
            wantedSystem.files.push_back(File("roms/snes/media/images/G" + std::to_string(i) + ".png", ExportFileRole::Media, 10));
        }
        snapshot.systems.push_back(std::move(system));
    }

    ExportWantedFile File(const std::string& path, ExportFileRole role, std::uint64_t size, std::int64_t time = BaseTime) const
    {
        ExportWantedFile file;
        file.path = path;
        file.role = role;
        file.sourceIndex = 0;
        file.origin.sourceName = "Source";
        file.origin.sourceId = snapshot.sources[0].id.ToString();
        file.origin.sharePath = "/" + path;
        file.origin.size = size;
        file.origin.time = time;
        return file;
    }

    ExportWantedFile* Find(const std::string& path)
    {
        for (ExportWantedFile& file : wantedSystem.files)
        {
            if (file.path == path)
                return &file;
        }
        return nullptr;
    }

    ExportWanted Wanted() const
    {
        ExportWanted wanted;
        wanted.systems.push_back(wantedSystem);
        return wanted;
    }

    ExportSnapshot snapshot;
    ExportSystemWanted wantedSystem;
};

const ExportRunPlanItem* ItemFor(const ExportRunPlan& plan, const std::string& path)
{
    for (const ExportRunPlanItem& item : plan.items)
    {
        if (item.path == path)
            return &item;
    }
    return nullptr;
}

// What an executed plan leaves: the manifest and the destination as they would be.
void Apply(const ExportRunPlan& plan, ExportManifest& manifest, TestMemoryDestination& destination)
{
    for (const ExportRunPlanItem& item : plan.items)
    {
        if (item.action == ExportAction::Add || item.action == ExportAction::Replace || (item.action == ExportAction::Keep && item.adopt))
        {
            ExportManifestFile file;
            file.path = item.path;
            file.size = item.size;
            file.time = item.origin.time;
            file.role = item.role;
            file.origin = item.origin;
            manifest.Set(file);
            destination.AddFile(item.path, item.size, item.origin.time);
        }
        else if (item.action == ExportAction::Remove || item.action == ExportAction::Forget)
        {
            if (item.action == ExportAction::Remove)
                destination.Remove(item.path);
            manifest.Erase(item.path);
        }
    }
    for (const ExportGameListWork& work : plan.gameLists)
    {
        if (work.action == ExportAction::Keep)
            continue;
        destination.SetText(work.path, work.text);
        ExportManifestFile file;
        file.path = work.path;
        file.size = work.text.size();
        file.time = BaseTime;
        file.role = ExportFileRole::GameList;
        file.origin.generated = true;
        manifest.Set(file);
    }
}

} // namespace

TEST_CASE("the first plan adds every wanted file and writes a game list; the plan after it changes nothing")
{
    Scenario scenario(3);
    const ExportWanted wanted = scenario.Wanted();
    ExportManifest manifest;
    TestMemoryDestination destination;
    const ExportRunPlan first = ExportPlanner::Plan(scenario.snapshot, wanted, manifest, destination);
    CHECK(first.added == 6);
    CHECK(first.kept == 0);
    CHECK(first.bytesToCopy == 100 + 101 + 102 + 30);
    REQUIRE(first.gameLists.size() == 1);
    CHECK(first.gameLists[0].action == ExportAction::Add);
    CHECK(first.gameLists[0].entriesAdded == 3);
    CHECK(first.gameLists[0].text.find("./media/images/G1.png") != std::string::npos);
    CHECK(!first.IsEmpty());

    Apply(first, manifest, destination);
    const ExportRunPlan second = ExportPlanner::Plan(scenario.snapshot, wanted, manifest, destination);
    CHECK(second.added == 0);
    CHECK(second.replaced == 0);
    CHECK(second.removed == 0);
    CHECK(second.kept == 6);
    REQUIRE(second.gameLists.size() == 1);
    CHECK(second.gameLists[0].action == ExportAction::Keep);
    CHECK(second.IsEmpty());
    CHECK(second.conflicts == 0);
}

TEST_CASE("a file whose source changed is replaced; the others are kept")
{
    Scenario scenario(2);
    ExportManifest manifest;
    TestMemoryDestination destination;
    Apply(ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination), manifest, destination);

    scenario.Find("roms/snes/G0.sfc")->origin.size = 555;
    scenario.Find("roms/snes/G1.sfc")->origin.time = BaseTime + 3600;
    const ExportRunPlan plan = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    CHECK(plan.replaced == 2);
    CHECK(plan.kept == 2);
    CHECK(ItemFor(plan, "roms/snes/G0.sfc")->action == ExportAction::Replace);
    CHECK(ItemFor(plan, "roms/snes/G0.sfc")->reason == "the source file changed");
    // A difference of a second or two is rounding, not a change.
    scenario.Find("roms/snes/G1.sfc")->origin.time = BaseTime + 1;
    CHECK(ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination).replaced == 1);
}

TEST_CASE("a file at the destination that RetroManager did not write is never replaced: it is a conflict")
{
    Scenario scenario(1);
    ExportManifest manifest;
    TestMemoryDestination destination;
    destination.AddFile("roms/snes/G0.sfc", 7, BaseTime - 50);
    destination.AddDirectory("roms/snes/media/images/G0.png");
    const ExportRunPlan plan = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    CHECK(plan.conflicts == 2);
    CHECK(plan.added == 0);
    CHECK(plan.replaced == 0);
    CHECK(ItemFor(plan, "roms/snes/G0.sfc")->action == ExportAction::Conflict);
    CHECK(ItemFor(plan, "roms/snes/media/images/G0.png")->action == ExportAction::Conflict);
    bool reported = false;
    for (const ExportProblem& problem : plan.problems)
        reported = reported || problem.kind == ExportProblemKind::Conflict;
    CHECK(reported);
}

TEST_CASE("a file that RetroManager wrote and the user changed since is not replaced either")
{
    Scenario scenario(1);
    ExportManifest manifest;
    TestMemoryDestination destination;
    Apply(ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination), manifest, destination);
    destination.AddFile("roms/snes/G0.sfc", 4242, BaseTime + 5000);
    scenario.Find("roms/snes/G0.sfc")->origin.size = 999;
    const ExportRunPlan plan = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    CHECK(ItemFor(plan, "roms/snes/G0.sfc")->action == ExportAction::Conflict);
    // One that is gone is added again.
    destination.Remove("roms/snes/media/images/G0.png");
    const ExportRunPlan again = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    CHECK(ItemFor(again, "roms/snes/media/images/G0.png")->action == ExportAction::Add);
}

TEST_CASE("a game taken out of the project loses its files and its entry; unknown files stay")
{
    Scenario scenario(2);
    ExportManifest manifest;
    TestMemoryDestination destination;
    Apply(ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination), manifest, destination);
    destination.AddFile("roms/snes/saves/G0.srm", 8192, BaseTime + 77);
    destination.AddFile("roms/snes/notes from the user.txt", 20, BaseTime + 78);

    // Game 1 is no longer included.
    scenario.snapshot.systems[0].games.pop_back();
    scenario.wantedSystem.games.pop_back();
    std::vector<ExportWantedFile> kept;
    for (const ExportWantedFile& file : scenario.wantedSystem.files)
    {
        if (file.path.find("G1") == std::string::npos)
            kept.push_back(file);
    }
    scenario.wantedSystem.files = kept;
    const ExportRunPlan plan = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    CHECK(plan.removed == 2);
    CHECK(ItemFor(plan, "roms/snes/G1.sfc")->action == ExportAction::Remove);
    CHECK(ItemFor(plan, "roms/snes/media/images/G1.png")->action == ExportAction::Remove);
    CHECK(ItemFor(plan, "roms/snes/saves/G0.srm") == nullptr);
    CHECK(ItemFor(plan, "roms/snes/notes from the user.txt") == nullptr);
    REQUIRE(plan.gameLists.size() == 1);
    CHECK(plan.gameLists[0].entriesRemoved == 1);
    CHECK(plan.gameLists[0].text.find("G1.sfc") == std::string::npos);
    CHECK(plan.gameLists[0].text.find("G0.sfc") != std::string::npos);
}

TEST_CASE("a file the user changed since it was written is kept when it is no longer wanted, and reported")
{
    Scenario scenario(1);
    ExportManifest manifest;
    TestMemoryDestination destination;
    Apply(ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination), manifest, destination);
    destination.AddFile("roms/snes/G0.sfc", 1, BaseTime + 9999);
    scenario.snapshot.systems[0].games.clear();
    scenario.wantedSystem.games.clear();
    scenario.wantedSystem.files.clear();
    const ExportRunPlan plan = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    CHECK(ItemFor(plan, "roms/snes/G0.sfc")->action == ExportAction::Forget);
    CHECK(ItemFor(plan, "roms/snes/media/images/G0.png")->action == ExportAction::Remove);
    bool reported = false;
    for (const ExportProblem& problem : plan.problems)
        reported = reported || problem.kind == ExportProblemKind::ChangedAtDestination;
    CHECK(reported);
    // A file that is already gone is only forgotten.
    destination.Remove("roms/snes/media/images/G0.png");
    CHECK(ItemFor(ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination), "roms/snes/media/images/G0.png")->action == ExportAction::Forget);
}

TEST_CASE("nothing is removed while a source could not be read")
{
    Scenario scenario(1);
    ExportManifest manifest;
    TestMemoryDestination destination;
    Apply(ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination), manifest, destination);
    scenario.wantedSystem.files.clear();
    ExportWanted wanted = scenario.Wanted();
    wanted.sourceFailure = true;
    const ExportRunPlan plan = ExportPlanner::Plan(scenario.snapshot, wanted, manifest, destination);
    CHECK(plan.removed == 0);
    CHECK(plan.forgotten == 0);
}

TEST_CASE("two different files wanted at one path, or at paths that differ only in case, are reported and the first is used")
{
    Scenario scenario(1);
    ExportWantedFile other = scenario.File("roms/snes/G0.sfc", ExportFileRole::Artifact, 5);
    other.origin.sharePath = "/elsewhere/G0.sfc";
    scenario.wantedSystem.files.push_back(other);
    ExportWantedFile sameFile = scenario.File("roms/snes/G0.sfc", ExportFileRole::Rom, 100);
    scenario.wantedSystem.files.push_back(sameFile);
    scenario.wantedSystem.files.push_back(scenario.File("roms/snes/g0.SFC", ExportFileRole::Artifact, 5));
    ExportManifest manifest;
    TestMemoryDestination destination;
    const ExportRunPlan plan = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    CHECK(plan.added == 2);
    int duplicates = 0;
    for (const ExportProblem& problem : plan.problems)
    {
        if (problem.kind == ExportProblemKind::DuplicateDestination)
            ++duplicates;
    }
    // The same file wanted twice (a shared disc) is not a problem; the two others are.
    CHECK(duplicates == 2);
}

TEST_CASE("Export New Data trusts the manifest for unchanged files and does not look at the destination for them")
{
    Scenario scenario(4);
    ExportManifest manifest;
    TestMemoryDestination destination;
    Apply(ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination), manifest, destination);

    // The user deleted a file at the destination; Export Data puts it back, Export New Data does not look.
    destination.Remove("roms/snes/G2.sfc");
    scenario.snapshot.mode = ExportMode::Everything;
    CHECK(ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination).added == 1);
    scenario.snapshot.mode = ExportMode::ChangesOnly;
    TestMemoryDestination counting;
    const ExportRunPlan trusted = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, counting);
    CHECK(trusted.added == 0);
    CHECK(trusted.kept == 8);
    // Only the game list is looked at (its text is not in the counting view, so the list is planned from nothing: not counted here).
    CHECK(counting.FindCount() <= 1);
    // A changed source is still found.
    scenario.Find("roms/snes/G3.sfc")->origin.size = 4;
    CHECK(ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination).replaced == 1);
}

TEST_CASE("metadata only and game lists only leave the ROM files alone")
{
    Scenario scenario(2);
    ExportManifest manifest;
    TestMemoryDestination destination;
    Apply(ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination), manifest, destination);
    scenario.Find("roms/snes/G0.sfc")->origin.size = 9999;
    scenario.Find("roms/snes/media/images/G0.png")->origin.size = 77;

    scenario.snapshot.mode = ExportMode::MetadataOnly;
    const ExportRunPlan metadata = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    CHECK(ItemFor(metadata, "roms/snes/G0.sfc") == nullptr);
    CHECK(ItemFor(metadata, "roms/snes/media/images/G0.png")->action == ExportAction::Replace);

    scenario.snapshot.mode = ExportMode::GamelistsOnly;
    const ExportRunPlan lists = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    CHECK(lists.items.empty());
    CHECK(lists.gameLists.size() == 1);

    // A game that is gone: its ROM stays in metadata-only mode (only media is in scope).
    scenario.snapshot.mode = ExportMode::MetadataOnly;
    scenario.wantedSystem.files.clear();
    scenario.wantedSystem.games.clear();
    scenario.snapshot.systems[0].games.clear();
    const ExportRunPlan gone = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    CHECK(ItemFor(gone, "roms/snes/G0.sfc") == nullptr);
    CHECK(ItemFor(gone, "roms/snes/media/images/G0.png")->action == ExportAction::Remove);
}

TEST_CASE("the destination's flags decide what is wanted: no media, no ROMs")
{
    Scenario scenario(1);
    scenario.snapshot.destination.exportMedia = false;
    ExportManifest manifest;
    TestMemoryDestination destination;
    const ExportRunPlan noMedia = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    CHECK(noMedia.added == 1);
    CHECK(noMedia.gameLists[0].text.find("<image>") == std::string::npos);
    scenario.snapshot.destination.exportMedia = true;
    scenario.snapshot.destination.exportRoms = false;
    const ExportRunPlan noRoms = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    CHECK(noRoms.added == 1);
    CHECK(noRoms.gameLists.empty());
}

TEST_CASE("a file an interrupted export left, with the size and time of its source, is taken as ours; any other is a conflict")
{
    Scenario scenario(2);
    ExportManifest manifest;
    manifest.MarkPending({"roms/snes/G0.sfc", "roms/snes/G1.sfc"});
    TestMemoryDestination destination;
    destination.AddFile("roms/snes/G0.sfc", 100, BaseTime);
    destination.AddFile("roms/snes/G1.sfc", 5, BaseTime);
    const ExportRunPlan plan = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    CHECK(ItemFor(plan, "roms/snes/G0.sfc")->action == ExportAction::Keep);
    CHECK(ItemFor(plan, "roms/snes/G0.sfc")->adopt);
    CHECK(ItemFor(plan, "roms/snes/G1.sfc")->action == ExportAction::Conflict);
}

TEST_CASE("a game list that is not well-formed is not overwritten and fails the export, the files are still planned")
{
    Scenario scenario(1);
    ExportManifest manifest;
    TestMemoryDestination destination;
    destination.SetText("roms/snes/gamelist.xml", "<gameList><game>");
    const ExportRunPlan plan = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    CHECK(plan.added == 2);
    CHECK(plan.gameLists.empty());
    CHECK(plan.HasFailureProblem());
}

TEST_CASE("an existing game list of the device is merged, backed up and written once; the plan after it is empty")
{
    Scenario scenario(1);
    ExportManifest manifest;
    TestMemoryDestination destination;
    destination.SetText("roms/snes/gamelist.xml", "<?xml version=\"1.0\"?>\n<gameList>\n<game><path>./Device.sfc</path><name>Device</name></game>\n</gameList>\n");
    const ExportRunPlan first = ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination);
    REQUIRE(first.gameLists.size() == 1);
    CHECK(first.gameLists[0].action == ExportAction::Replace);
    CHECK(first.gameLists[0].backupPath == "roms/snes/gamelist.xml.retromanager.bak");
    CHECK(first.gameLists[0].text.find("Device.sfc") != std::string::npos);
    Apply(first, manifest, destination);
    CHECK(ExportPlanner::Plan(scenario.snapshot, scenario.Wanted(), manifest, destination).IsEmpty());
}

TEST_CASE("plan time for 5,000 games [perf]")
{
    char* value = nullptr;
    std::size_t length = 0;
    const bool enabled = _dupenv_s(&value, &length, "RETRO_PERF") == 0 && value != nullptr;
    std::free(value);
    if (!enabled)
        return;
    Scenario scenario(5000);
    ExportManifest manifest;
    TestMemoryDestination destination;
    const ExportWanted wanted = scenario.Wanted();
    const ExportRunPlan first = ExportPlanner::Plan(scenario.snapshot, wanted, manifest, destination);
    Apply(first, manifest, destination);
    const ExportRunPlan second = ExportPlanner::Plan(scenario.snapshot, wanted, manifest, destination);
    scenario.snapshot.mode = ExportMode::ChangesOnly;
    const ExportRunPlan changes = ExportPlanner::Plan(scenario.snapshot, wanted, manifest, destination);
    std::printf("  plan, 5,000 games (10,000 files), empty destination: %.3f s (%zu files to add, game list %zu bytes)\n", first.seconds, first.added, first.gameLists[0].text.size());
    std::printf("  plan, nothing changed (Export Data): %.3f s (%zu kept)\n", second.seconds, second.kept);
    std::printf("  plan, nothing changed (Export New Data): %.3f s (%zu kept)\n", changes.seconds, changes.kept);
    CHECK(second.IsEmpty());
}
