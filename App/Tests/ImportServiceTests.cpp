// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <format>
#include <string>
#include <vector>

#include "Data/Games/MetaDataMapEntry.h"
#include "GDDescription.h"
#include "GDLoader.h"
#include "GDRegistry.h"
#include "Import/ImportApplier.h"
#include "Import/ImportService.h"
#include "Import/ImportSnapshotBuilder.h"
#include "Support/TestBytes.h"
#include "Support/TestImportProject.h"
#include "Support/TestTreeSources.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

void AddMapEntry(RetroFilesSource& source, const std::string& src, const std::string& dst = {})
{
    auto entry = GDRegistry::Instance().Create<MetaDataMapEntry>(CreateMode::New);
    entry->SetSrcTag(src);
    entry->SetDstTag(dst);
    REQUIRE(source.AddChild(std::move(entry)).has_value());
}

// A share folder "files/<name>" with games "Quest" and "Racer" of system snes, both with a description.
void MakeShare(TestImportProject& project, const std::string& name, const std::vector<TestListEntry>& entries, const std::string& system = "snes")
{
    const std::filesystem::path root = project.FilesRoot() / name;
    TestImportProject::WriteGameList(root, system, entries);
    for (const TestListEntry& entry : entries)
        TestImportProject::WriteFile(root / "roms" / system / entry.path);
}

TestListEntry Entry(const std::string& file, const std::string& name)
{
    TestListEntry entry;
    entry.path = "./" + file;
    entry.name = name;
    return entry;
}

} // namespace

TEST_CASE("Import Data creates the games of a share folder with their metadata and media")
{
    TestImportProject project("ImportCreate");
    TestListEntry quest = Entry("Quest.sfc", "Example Quest");
    quest.developer = "Made Up Works";
    quest.screenScraperId = 321;
    quest.tags["image"] = "./media/images/Quest.png";
    quest.tags["controlpanel"] = "./media/controlpanel/Quest.png";
    TestListEntry racer = Entry("Racer.sfc", "Example Racer");
    racer.favorite = true;
    MakeShare(project, "share", {quest, racer});
    TestImportProject::WriteFile(project.FilesRoot() / "share" / "roms" / "snes" / "media" / "images" / "Quest.png");
    TestImportProject::WriteFile(project.FilesRoot() / "share" / "roms" / "snes" / "media" / "controlpanel" / "Quest.png");
    RetroFolderSource* source = project.AddFolder("Share", "files/share", true, true);
    project.AddSystem("snes");

    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(result.applied.created == 2);
    CHECK(result.problems.empty());
    REQUIRE(project.GameCount("snes") == 2);
    RetroGame* game = project.Game("snes", "Example Quest");
    REQUIRE(game != nullptr);
    CHECK(game->IsIncluded());
    CHECK(game->RomPath() == "./Quest.sfc");
    CHECK(game->Developer() == "Made Up Works");
    CHECK(game->ScreenScraperId() == 321);
    CHECK(game->ImagePath() == "./media/images/Quest.png");
    CHECK(game->SourceForRom() == source);
    CHECK(game->SourceForImagePath() == source);
    REQUIRE(game->CustomMediaPaths().size() == 1);
    CHECK(game->CustomMediaPaths()[0].first == "controlpanel");
    CHECK(project.Game("snes", "Example Racer")->IsFavorite());
    CHECK(project.Stack().UndoText().find("Import Data") != std::string::npos);
    CHECK(result.SummaryText().find("added 2 game(s)") != std::string::npos);
}

TEST_CASE("Import Data scans a folder that has no game list, and names the games after the files")
{
    TestImportProject project("ImportScan");
    const std::filesystem::path roms = project.FilesRoot() / "plain" / "snes";
    TestImportProject::WriteFile(roms / "Alpha Quest.sfc");
    TestImportProject::WriteFile(roms / "Disc Game" / "Disc Game.sfc");
    TestImportProject::WriteFile(roms / "notes.txt");
    project.AddFolder("Plain", "files/plain", true, false);
    project.AddSystem("snes");
    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(result.applied.created == 2);
    RetroGame* alpha = project.Game("snes", "Alpha Quest");
    REQUIRE(alpha != nullptr);
    CHECK(alpha->RomPath() == "./Alpha Quest.sfc");
    RetroGame* disc = project.Game("snes", "Disc Game");
    REQUIRE(disc != nullptr);
    CHECK(disc->RomPath() == "./Disc Game/Disc Game.sfc");
    CHECK(disc->Description().empty());
}

TEST_CASE("Import Data from a disk image and a folder, the image first")
{
    TestImportProject project("ImportImage");
    TestShareTree tree;
    TestListEntry quest = Entry("Quest.sfc", "Example Quest");
    quest.developer = "Image Studio";
    tree.AddDirectory("/roms");
    tree.AddDirectory("/roms/snes");
    tree.AddFile("/roms/snes/gamelist.xml", TestBytes::FromText(TestImportProject::GameListXml({quest})));
    tree.AddFile("/roms/snes/Quest.sfc", TestBytes::FromText("rom"));
    TestTreeSources images("ImportImageSource", tree);

    TestListEntry questFolder = Entry("Quest.sfc", "Example Quest");
    questFolder.developer = "Folder Studio";
    MakeShare(project, "share", {questFolder, Entry("Extra.sfc", "Extra Game")});
    RetroImageSource* image = project.AddImage("Image", images.ImagePath().string(), true, true);
    RetroFolderSource* folder = project.AddFolder("Share", "files/share", true, false);
    project.AddSystem("snes");

    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(result.problems.empty());
    CHECK(project.GameCount("snes") == 2);
    RetroGame* quest2 = project.Game("snes", "Example Quest");
    REQUIRE(quest2 != nullptr);
    CHECK(quest2->Developer() == "Image Studio");
    CHECK(quest2->SourceForRom() == image);
    CHECK(project.Game("snes", "Extra Game")->SourceForRom() == folder);
    CHECK(result.lowerPriorityEntries == 1);
}

TEST_CASE("A source that cannot be opened is a problem, not a failure")
{
    TestImportProject project("ImportBadSource");
    MakeShare(project, "share", {Entry("Quest.sfc", "Example Quest")});
    project.AddImage("Missing Image", "files/none.img", true, true);
    project.AddFolder("Missing Folder", "files/nowhere", true, true);
    project.AddFolder("Unset Folder", "", true, true);
    project.AddFolder("Share", "files/share", true, false);
    project.AddSystem("snes");
    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(project.GameCount("snes") == 1);
    REQUIRE(result.problems.size() == 3);
    CHECK(result.problems[0].source == "Missing Image");
    CHECK(result.problems[1].message.find("does not exist") != std::string::npos);
    CHECK(result.SummaryText().find("3 problem(s)") != std::string::npos);

    // A damaged image is reported the same way.
    TestImportProject damaged("ImportDamagedImage");
    TestImportProject::WriteFile(damaged.FilesRoot() / "bad.img", "this is not a disk image");
    damaged.AddImage("Bad", "files/bad.img", true, true);
    damaged.AddSystem("snes");
    const ImportResult badResult = damaged.Run(damaged.Request(ImportCommandKind::ImportData));
    REQUIRE(badResult.problems.size() == 1);
    CHECK(badResult.problems[0].message.find("cannot be read") != std::string::npos);
}

TEST_CASE("The metadata map filters media: include with a remap, exclude, and files that are not there are dropped")
{
    TestImportProject project("ImportMap");
    TestListEntry quest = Entry("Quest.sfc", "Example Quest");
    quest.tags["image"] = "./media/images/Quest.png";
    quest.tags["marquee"] = "./media/marquee/Quest.png";
    quest.tags["video"] = "./videos/Quest.mp4";   // listed but not on disk
    quest.tags["mix"] = "./media/mixes/Quest.png";
    MakeShare(project, "share", {quest});
    const std::filesystem::path system = project.FilesRoot() / "share" / "roms" / "snes";
    for (const char* path : {"media/images/Quest.png", "media/marquee/Quest.png", "media/mixes/Quest.png"})
        TestImportProject::WriteFile(system / path);
    RetroFolderSource* source = project.AddFolder("Share", "files/share", true, true);
    AddMapEntry(*source, "MIX", "Thumbnail");
    AddMapEntry(*source, "video");
    project.AddSystem("snes");
    project.Run(project.Request(ImportCommandKind::ImportData));
    RetroGame* game = project.Game("snes", "Example Quest");
    REQUIRE(game != nullptr);
    // Include mode: only the listed kinds; mix is published as thumbnail; the video file does not exist.
    CHECK(game->ImagePath().empty());
    CHECK(game->ThumbnailPath() == "./media/mixes/Quest.png");
    CHECK(game->VideoPath().empty());

    // Exclude mode: everything but the listed kinds.
    source->SetMetaDataMode(MetaDataListMode::Exclude);
    project.Run(project.Request(ImportCommandKind::UpdateMetadata));
    CHECK(game->ImagePath() == "./media/images/Quest.png");
    CHECK(game->MarqueePath() == "./media/marquee/Quest.png");
    CHECK(game->MixPath().empty());
    CHECK(game->ThumbnailPath().empty());
}

TEST_CASE("Media are found by a search pattern, in the standard tags, with the manuals folder probed")
{
    TestImportProject project("ImportPattern");
    MakeShare(project, "roms", {Entry("Quest.sfc", "Example Quest")});
    const std::filesystem::path art = project.FilesRoot() / "art" / "roms" / "snes";
    TestImportProject::WriteFile(art / "media" / "image" / "quest.PNG");
    TestImportProject::WriteFile(art / "media" / "video" / "Quest.mp4");
    TestImportProject::WriteFile(art / "manuals" / "Quest.pdf");
    TestImportProject::WriteFile(art / "media" / "image" / "Other.png");
    project.AddFolder("Roms", "files/roms", true, false);
    RetroFolderSource* artSource = project.AddFolder("Art", "files/art", false, true);
    artSource->SetMediaSearchPattern("media/{Tag}/{GameName}.*");
    project.AddSystem("snes");
    project.Run(project.Request(ImportCommandKind::ImportData));
    RetroGame* game = project.Game("snes", "Example Quest");
    REQUIRE(game != nullptr);
    // The pattern source has no game list and no ROMs: the media are searched by the ROM path of the game.
    CHECK(game->ImagePath() == "media/image/quest.PNG");
    CHECK(game->VideoPath() == "media/video/Quest.mp4");
    CHECK(game->ManualPath() == "manuals/Quest.pdf");
    CHECK(game->SourceForVideoPath() == artSource);
    CHECK(game->MarqueePath().empty());
}

TEST_CASE("Import Data refreshes existing games but never the user's selection, and excludes games no source lists")
{
    TestImportProject project("ImportRefresh");
    TestListEntry quest = Entry("Quest.sfc", "Example Quest");
    quest.developer = "New Studio";
    MakeShare(project, "share", {quest});
    project.AddFolder("Share", "files/share", true, true);
    RetroSystem* system = project.AddSystem("snes");
    RetroGame* existing = project.AddGame(system, "Example Quest", "./Quest.sfc", false);
    existing->SetMakeFavorite(true);
    existing->SetMakeKidGame(true);
    existing->SetOurRanking(7);
    existing->SetDeveloper("Old Studio");
    existing->SetIsFavorite(false);
    RetroGame* gone = project.AddGame(system, "Gone Game", "./Gone.sfc", true);
    RetroGame* typed = project.AddGame(system, "Typed Game", "./Typed.sfc", true);
    typed->SetDescription("typed by the user");
    typed->MetadataOriginsMutable().emplace_back("Description", MetadataOrigin::User);
    TestListEntry typedEntry = Entry("Typed.sfc", "Typed Game");
    typedEntry.desc = "text from the source";
    MakeShare(project, "share", {quest, typedEntry});

    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(result.applied.created == 0);
    CHECK(existing->Developer() == "New Studio");
    CHECK_FALSE(existing->IsIncluded());
    CHECK(existing->MakeFavorite());
    CHECK(existing->MakeKidGame());
    CHECK(existing->OurRanking() == 7);
    CHECK(typed->Description() == "typed by the user");
    CHECK_FALSE(gone->IsIncluded());
    CHECK(result.applied.excluded == 1);
    CHECK(project.Stack().UndoText().find("Import Data") != std::string::npos);
}

TEST_CASE("A second identical import changes nothing: no dirty state, no undo entry")
{
    TestImportProject project("ImportTwice");
    TestListEntry quest = Entry("Quest.sfc", "Example Quest");
    quest.tags["image"] = "./media/images/Quest.png";
    MakeShare(project, "share", {quest, Entry("Racer.sfc", "Example Racer")});
    TestImportProject::WriteFile(project.FilesRoot() / "share" / "roms" / "snes" / "media" / "images" / "Quest.png");
    project.AddFolder("Share", "files/share", true, true);
    project.AddSystem("snes");
    project.Run(project.Request(ImportCommandKind::ImportData));
    project.Save();
    REQUIRE_FALSE(project.Document().IsDirty());
    const std::size_t entries = project.Stack().Count();

    const ImportResult second = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(second.applied.created == 0);
    CHECK(second.applied.updated == 0);
    CHECK(second.applied.excluded == 0);
    CHECK(second.plannedUpdates == 0);
    CHECK_FALSE(project.Document().IsDirty());
    CHECK(project.Stack().Count() == entries);
    CHECK(project.Stack().IsAtSavedState(project.Document()));
}

TEST_CASE("Undo and redo of an import restore the exact state")
{
    TestImportProject project("ImportUndo");
    TestListEntry quest = Entry("Quest.sfc", "Example Quest");
    quest.developer = "New Studio";
    quest.tags["image"] = "./media/images/Quest.png";
    MakeShare(project, "share", {quest, Entry("Fresh.sfc", "Fresh Game")});
    TestImportProject::WriteFile(project.FilesRoot() / "share" / "roms" / "snes" / "media" / "images" / "Quest.png");
    project.AddFolder("Share", "files/share", true, true);
    RetroSystem* system = project.AddSystem("snes");
    RetroGame* existing = project.AddGame(system, "Example Quest", "./Quest.sfc", true);
    existing->SetDeveloper("Old Studio");
    project.AddGame(system, "Gone Game", "./Gone.sfc", true);

    GDDocument before("Before");
    GDDocument after("After");
    const std::filesystem::path beforeState = project.SaveSnapshot("before");
    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    REQUIRE(result.applied.created == 1);
    REQUIRE(result.applied.updated == 1);
    REQUIRE(result.applied.excluded == 1);
    CHECK(project.Stack().Count() == 1); // one undo step for everything
    CHECK(project.Document().IsDirty());
    const std::filesystem::path afterState = project.SaveSnapshot("after");

    project.Stack().Undo();
    CHECK(project.DifferenceFrom(beforeState, before).empty());
    CHECK(project.GameCount("snes") == 2);
    project.Stack().Redo();
    CHECK(project.DifferenceFrom(afterState, after).empty());
    CHECK(project.GameCount("snes") == 3);
}

TEST_CASE("Import New Games only adds; Prune Missing Games only excludes; both work on one system")
{
    TestImportProject project("ImportNewPrune");
    TestListEntry quest = Entry("Quest.sfc", "Example Quest");
    quest.developer = "Changed Studio";
    MakeShare(project, "share", {quest, Entry("Fresh.sfc", "Fresh Game")});
    TestImportProject::WriteGameList(project.FilesRoot() / "share", "nes", {Entry("Nes.nes", "Nes Game")});
    project.AddFolder("Share", "files/share", true, true);
    RetroSystem* snes = project.AddSystem("snes");
    RetroSystem* nes = project.AddSystem("nes");
    RetroGame* existing = project.AddGame(snes, "Example Quest", "./Quest.sfc", true);
    existing->SetDeveloper("Old Studio");
    RetroGame* gone = project.AddGame(snes, "Gone Game", "./Gone.sfc", true);

    const ImportResult added = project.Run(project.Request(ImportCommandKind::ImportNewGames, "snes"));
    CHECK(added.applied.created == 1);
    CHECK(added.applied.updated == 0);
    CHECK(existing->Developer() == "Old Studio");
    CHECK(gone->IsIncluded());
    CHECK(project.GameCount("nes") == 0);
    CHECK(project.Stack().UndoText().find("Import New Games") != std::string::npos);

    const ImportResult pruned = project.Run(project.Request(ImportCommandKind::PruneMissingGames, "snes"));
    CHECK(pruned.applied.excluded == 1);
    CHECK_FALSE(gone->IsIncluded());
    CHECK(existing->IsIncluded());
    CHECK(project.Stack().UndoText().find("Prune Missing Games") != std::string::npos);
    (void)nes;
}

TEST_CASE("Update Metadata resolves the media of the selected games, or of a system, in one undo step")
{
    TestImportProject project("ImportUpdateMeta");
    TestListEntry quest = Entry("Quest.sfc", "Example Quest");
    quest.tags["image"] = "./media/images/Quest.png";
    TestListEntry racer = Entry("Racer.sfc", "Example Racer");
    racer.tags["image"] = "./media/images/Racer.png";
    MakeShare(project, "share", {quest, racer});
    for (const char* name : {"Quest.png", "Racer.png"})
        TestImportProject::WriteFile(project.FilesRoot() / "share" / "roms" / "snes" / "media" / "images" / name);
    project.AddFolder("Share", "files/share", false, true);
    RetroSystem* system = project.AddSystem("snes");
    RetroGame* a = project.AddGame(system, "Example Quest", "./Quest.sfc");
    RetroGame* b = project.AddGame(system, "Example Racer", "./Racer.sfc");

    ImportRequest request = project.Request(ImportCommandKind::UpdateMetadata);
    request.games.push_back(a->Id());
    const ImportResult one = project.Run(request);
    CHECK(one.applied.updated == 1);
    CHECK(a->ImagePath() == "./media/images/Quest.png");
    CHECK(b->ImagePath().empty());

    const ImportResult all = project.Run(project.Request(ImportCommandKind::UpdateMetadata, "snes"));
    CHECK(all.applied.updated == 1);
    CHECK(b->ImagePath() == "./media/images/Racer.png");
    CHECK(project.Stack().UndoText().find("Update Metadata") != std::string::npos);
}

TEST_CASE("Import Game IDs Only sets the id from the lists and nothing else")
{
    TestImportProject project("ImportIds");
    TestListEntry quest = Entry("Quest.sfc", "Example Quest");
    quest.gameId = 4242;
    quest.developer = "Must Not Be Copied";
    MakeShare(project, "share", {quest});
    project.AddFolder("Share", "files/share", true, true);
    RetroSystem* system = project.AddSystem("snes");
    RetroGame* game = project.AddGame(system, "Example Quest", "./Quest.sfc");
    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportGameIds));
    CHECK(result.applied.updated == 1);
    CHECK(game->GameId() == 4242);
    CHECK(game->Developer().empty());
    CHECK(result.SummaryText().find("game id of 1 game(s)") != std::string::npos);

    // A folder given by the caller replaces the project's sources.
    TestListEntry other = Entry("Quest.sfc", "Example Quest");
    other.gameId = 7;
    const std::filesystem::path folder = project.FilesRoot() / "ids";
    TestImportProject::WriteGameList(folder, "snes", {other});
    ImportRequest request = project.Request(ImportCommandKind::ImportGameIds);
    request.sourcesOverride.push_back(ImportSnapshotBuilder::FolderSource(folder, "Ids Folder"));
    project.Run(request);
    CHECK(game->GameId() == 7);
}

TEST_CASE("Games that moved to another extension are relinked")
{
    TestImportProject project("ImportRelink");
    MakeShare(project, "share", {Entry("Other.sfc", "Other Game")});
    TestImportProject::WriteFile(project.FilesRoot() / "share" / "roms" / "snes" / "Moved.smc");
    project.AddFolder("Share", "files/share", true, false);
    RetroSystem* system = project.AddSystem("snes");
    RetroGame* moved = project.AddGame(system, "Moved Game", "./Moved.sfc");
    RetroGame* gone = project.AddGame(system, "Gone Game", "./Gone.sfc");
    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(moved->RomPath() == "./Moved.smc");
    CHECK(moved->IsIncluded());
    CHECK_FALSE(gone->IsIncluded());
    CHECK(result.relinked == 1);
}

TEST_CASE("Names with slashes and colons, and duplicate names, import and survive save and load")
{
    TestImportProject project("ImportNames");
    std::vector<TestListEntry> entries;
    entries.push_back(Entry("a.sfc", "Mario: Part 1/2"));
    entries.push_back(Entry("b.sfc", "Mario: Part 1/2"));
    entries.push_back(Entry("c.sfc", "What? Why* \"Q\" | <x>"));
    entries.push_back(Entry("d.sfc", " Padded Name "));
    entries.push_back(Entry("e.sfc", "Dup"));
    entries.push_back(Entry("f.sfc", "Dup"));
    MakeShare(project, "share", entries);
    project.AddFolder("Share", "files/share", true, false);
    project.AddSystem("snes");
    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(result.applied.created == 6);
    REQUIRE(project.GameCount("snes") == 6);
    CHECK(project.Game("snes", "Mario: Part 1/2") != nullptr);
    CHECK(project.Game("snes", " Padded Name ") != nullptr);

    project.Save();
    GDDocument loaded("Loaded");
    GDLoader loader(GDDescription::Instance());
    REQUIRE(loader.LoadProject(loaded, project.Root()).has_value());
    CHECK(loader.Problems().empty());
    std::vector<std::string> names;
    // Project > Games > Systems > snes > games.
    for (const auto& games : loaded.Root()->Children())
        for (const auto& systems : games->Children())
            for (const auto& system : systems->Children())
                for (const auto& game : system->Children())
                    names.push_back(game->Name());
    std::sort(names.begin(), names.end());
    CHECK(names == std::vector<std::string>{" Padded Name ", "Dup", "Dup", "Mario: Part 1/2", "Mario: Part 1/2", "What? Why* \"Q\" | <x>"});

    // An import again matches by ROM path: nothing is added and nothing changes.
    const ImportResult again = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(again.plannedCreates == 0);
    CHECK(again.plannedUpdates == 0);
}

TEST_CASE("The apply step skips what changed after the snapshot instead of failing")
{
    TestImportProject project("ImportConcurrent");
    TestListEntry quest = Entry("Quest.sfc", "Example Quest");
    quest.developer = "New Studio";
    MakeShare(project, "share", {quest, Entry("Fresh.sfc", "Fresh Game"), Entry("Other.sfc", "Other Game")});
    project.AddFolder("Share", "files/share", true, false);
    RetroSystem* snes = project.AddSystem("snes");
    RetroSystem* nes = project.AddSystem("nes");
    RetroGame* existing = project.AddGame(snes, "Example Quest", "./Quest.sfc");
    existing->SetDeveloper("Old Studio");
    RetroGame* gone = project.AddGame(snes, "Gone Game", "./Gone.sfc");
    RetroGame* vanishing = project.AddGame(snes, "Vanishing", "./Vanishing.sfc");
    vanishing->SetDeveloper("x");
    TestListEntry vanishingEntry = Entry("Vanishing.sfc", "Vanishing");
    vanishingEntry.developer = "y";
    TestImportProject::WriteGameList(project.FilesRoot() / "share", "snes", {quest, Entry("Fresh.sfc", "Fresh Game"), vanishingEntry});
    // The folder is scanned beside its list, so Other.sfc has to be gone too.
    std::filesystem::remove(project.FilesRoot() / "share" / "roms" / "snes" / "Other.sfc");

    ImportRequest request = project.Request(ImportCommandKind::ImportData);
    ImportSnapshot snapshot = *ImportSnapshotBuilder::Build(project.Document(), request, project.Table());
    ImportSourceSet sources(snapshot.sources);
    ImportPlan plan = ImportService::ReadAndPlan(snapshot, sources, nullptr);
    REQUIRE(plan.creates.size() == 1);
    REQUIRE(plan.updates.size() == 2);
    REQUIRE(plan.excludes.size() == 1);

    // The user edits while the import read: one value changed, one game deleted, one game already excluded, one system deleted.
    existing->SetDeveloper("Typed meanwhile");
    gone->SetIsIncluded(false);
    GDItem* vanishingParent = snes;
    auto removed = vanishingParent->RemoveChild(vanishing);
    REQUIRE(removed != nullptr);
    (void)nes;

    ImportApplier applier(project.Document(), project.Stack(), plan, ImportService::SystemIds(snapshot), "Import Data");
    applier.ApplyAll();
    applier.Commit();
    CHECK(applier.Result().created == 1);
    CHECK(applier.Result().excluded == 0);
    CHECK(applier.Result().skipped >= 2);
    CHECK(existing->Developer() == "Typed meanwhile");
    CHECK_FALSE(applier.Result().notes.empty());

    // The system itself is gone: its new games are skipped with a note.
    ImportApplier orphan(project.Document(), project.Stack(), plan, std::vector<UniqueId>{UniqueId(0x777)}, "Import Data");
    orphan.ApplyAll();
    orphan.Commit();
    CHECK(orphan.Result().created == 0);
    CHECK(orphan.Result().skipped >= 1);
}

TEST_CASE("An applier that is destroyed before Commit leaves the project as it was")
{
    TestImportProject project("ImportAbort");
    MakeShare(project, "share", {Entry("a.sfc", "A"), Entry("b.sfc", "B"), Entry("c.sfc", "C")});
    project.AddFolder("Share", "files/share", true, false);
    project.AddSystem("snes");
    project.Save();
    ImportSnapshot snapshot = *ImportSnapshotBuilder::Build(project.Document(), project.Request(ImportCommandKind::ImportData), project.Table());
    ImportSourceSet sources(snapshot.sources);
    {
        ImportApplier applier(project.Document(), project.Stack(), ImportService::ReadAndPlan(snapshot, sources, nullptr), ImportService::SystemIds(snapshot), "Import Data");
        CHECK_FALSE(applier.ApplySlice(std::chrono::milliseconds(0)));
        CHECK(applier.Done() == 1);
        CHECK(project.GameCount("snes") == 1);
    }
    CHECK(project.GameCount("snes") == 0);
    CHECK(project.Stack().Count() == 0);
    CHECK_FALSE(project.Document().IsDirty());
}

namespace
{

// A collection "files/main" and a tree of hacks "files/hacks" as the second source, both for ROMs and media.
struct HackShares
{
    TestImportProject project;
    RetroFolderSource* main = nullptr;
    RetroFolderSource* hacks = nullptr;

    explicit HackShares(const std::string& name) : project(name)
    {
        TestListEntry quest = Entry("Quest.sfc", "Example Quest");
        quest.screenScraperId = 321;
        MakeShare(project, "main", {quest});
        TestListEntry hack = Entry("Quest Hard.sfc", "Example Quest");
        hack.screenScraperId = 321;
        TestListEntry other = Entry("Homebrew.sfc", "Made Up Homebrew");
        MakeShare(project, "hacks", {hack, other});
        main = project.AddFolder("Main", "files/main", true, true);
        hacks = project.AddFolder("Hacks", "files/hacks", true, true);
        hacks->SetNewGamesNotIncluded(true);
        project.AddSystem("snes");
    }

    RetroGame* ByPath(const std::string& romPath)
    {
        for (const auto& child : project.System("snes")->Children())
        {
            auto* game = dynamic_cast<RetroGame*>(child.get());
            if (game != nullptr && game->RomPath() == romPath)
                return game;
        }
        return nullptr;
    }
};

} // namespace

TEST_CASE("Extra games arrive not included; a second import, Prune and Undo keep what the user ticked")
{
    HackShares f("ImportExtra");
    f.project.Save();
    const std::filesystem::path before = f.project.SaveSnapshot("before");

    const ImportResult first = f.project.Run(f.project.Request(ImportCommandKind::ImportData));
    CHECK(first.applied.created == 3);
    CHECK(first.applied.createdNotIncluded == 2);
    CHECK(first.SummaryText().find("2 of the added games not included") != std::string::npos);
    CHECK(f.ByPath("./Quest.sfc")->IsIncluded());
    CHECK(f.ByPath("./Quest.sfc")->SourceForRom() == f.main);
    CHECK_FALSE(f.ByPath("./Quest Hard.sfc")->IsIncluded());
    CHECK(f.ByPath("./Quest Hard.sfc")->SourceForRom() == f.hacks);
    CHECK_FALSE(f.ByPath("./Homebrew.sfc")->IsIncluded());

    f.project.Stack().Undo();
    GDDocument copy("ImportTest");
    CHECK(f.project.DifferenceFrom(before, copy) == "");
    f.project.Stack().Redo();
    CHECK_FALSE(f.ByPath("./Homebrew.sfc")->IsIncluded());

    // The user ticks one.
    f.ByPath("./Quest Hard.sfc")->SetIsIncluded(true);
    f.project.Save();
    const std::size_t commands = f.project.Stack().Count();
    for (const ImportCommandKind kind : {ImportCommandKind::ImportData, ImportCommandKind::ImportNewGames, ImportCommandKind::PruneMissingGames})
    {
        const ImportResult again = f.project.Run(f.project.Request(kind, "snes"));
        CHECK_FALSE(again.ChangedProject());
        CHECK(again.SummaryText().find("not included (their source") == std::string::npos);
    }
    CHECK(f.project.Stack().Count() == commands);
    CHECK_FALSE(f.project.Document().IsDirty());
    CHECK(f.ByPath("./Quest Hard.sfc")->IsIncluded());
    CHECK_FALSE(f.ByPath("./Homebrew.sfc")->IsIncluded());

    // The setting and the games' state are in the saved project.
    GDDocument loaded("ImportTest");
    CHECK(f.project.DifferenceFrom(f.project.SaveSnapshot("after"), loaded) == "");
}

TEST_CASE("A moved original is not relinked to a hack of the same file name, and a hack is not relinked to the original")
{
    HackShares f("ImportExtraRelink");
    f.project.Run(f.project.Request(ImportCommandKind::ImportData));
    f.ByPath("./Quest Hard.sfc")->SetIsIncluded(true);

    // The original's file goes; the hacks folder gets a file of the same base name.
    const std::filesystem::path main = f.project.FilesRoot() / "main" / "roms" / "snes";
    const std::filesystem::path hacks = f.project.FilesRoot() / "hacks" / "roms" / "snes";
    std::filesystem::remove(main / "Quest.sfc");
    TestImportProject::WriteGameList(f.project.FilesRoot() / "main", "snes", {});
    TestImportProject::WriteFile(hacks / "Quest.zip");
    // The hack's file goes; the collection has one of the same base name.
    std::filesystem::remove(hacks / "Quest Hard.sfc");
    TestImportProject::WriteGameList(f.project.FilesRoot() / "hacks", "snes", {Entry("Homebrew.sfc", "Made Up Homebrew")});
    TestImportProject::WriteFile(main / "Quest Hard.zip");

    const ImportResult result = f.project.Run(f.project.Request(ImportCommandKind::ImportData));
    CHECK(result.relinked == 0);
    CHECK_FALSE(f.ByPath("./Quest.sfc")->IsIncluded());
    CHECK_FALSE(f.ByPath("./Quest Hard.sfc")->IsIncluded());
    REQUIRE(f.ByPath("./Quest.zip") != nullptr);
    CHECK_FALSE(f.ByPath("./Quest.zip")->IsIncluded());
    REQUIRE(f.ByPath("./Quest Hard.zip") != nullptr);
    CHECK(f.ByPath("./Quest Hard.zip")->IsIncluded());
}

TEST_CASE("Switching the setting after an import keeps IsIncluded both ways")
{
    HackShares f("ImportExtraSwitch");
    f.hacks->SetNewGamesNotIncluded(false);
    f.project.Run(f.project.Request(ImportCommandKind::ImportData));
    // Without the setting the hack was taken for another copy of the original.
    CHECK(f.ByPath("./Quest Hard.sfc") == nullptr);
    CHECK(f.ByPath("./Homebrew.sfc")->IsIncluded());

    f.hacks->SetNewGamesNotIncluded(true);
    const ImportResult on = f.project.Run(f.project.Request(ImportCommandKind::ImportData));
    CHECK(on.applied.created == 1);
    CHECK_FALSE(f.ByPath("./Quest Hard.sfc")->IsIncluded());
    CHECK(f.ByPath("./Homebrew.sfc")->IsIncluded());

    f.hacks->SetNewGamesNotIncluded(false);
    const ImportResult off = f.project.Run(f.project.Request(ImportCommandKind::ImportData));
    CHECK(off.applied.created == 0);
    CHECK(off.applied.excluded == 0);
    CHECK_FALSE(f.ByPath("./Quest Hard.sfc")->IsIncluded());
    CHECK(f.ByPath("./Homebrew.sfc")->IsIncluded());
}

TEST_CASE("A hacks folder that cannot be read or lacks the system changes no game of the other kind")
{
    HackShares f("ImportExtraMissing");
    f.project.Run(f.project.Request(ImportCommandKind::ImportData));
    f.ByPath("./Quest Hard.sfc")->SetIsIncluded(true);

    const std::string folder = f.hacks->FolderPath();
    f.hacks->SetFolderPath("files/not there");
    f.project.Run(f.project.Request(ImportCommandKind::ImportData));
    f.project.Run(f.project.Request(ImportCommandKind::PruneMissingGames, "snes"));
    CHECK(f.ByPath("./Quest Hard.sfc")->IsIncluded());
    CHECK(f.ByPath("./Quest.sfc")->IsIncluded());

    f.hacks->SetFolderPath(folder);
    f.main->SetFolderPath("files/not there");
    f.project.Run(f.project.Request(ImportCommandKind::ImportData));
    f.project.Run(f.project.Request(ImportCommandKind::PruneMissingGames, "snes"));
    CHECK(f.ByPath("./Quest Hard.sfc")->IsIncluded());
    CHECK(f.ByPath("./Quest.sfc")->IsIncluded());
}
