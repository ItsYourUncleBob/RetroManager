// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include "Data/Games/GamesConfig.h"
#include "Data/Games/GamesData.h"
#include "GDMainThreadQueue.h"
#include "GDRenameCommand.h"
#include "GDWorkerPool.h"
#include "Identify/IdentifyRunner.h"
#include "Identify/IdentifyService.h"
#include "Support/TestDatFiles.h"
#include "Support/TestImportProject.h"
#include "Support/TestMainThread.h"
#include "Support/TestValues.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// A project with the systems snes and mame, a folder for DAT files, and helpers.
struct Fixture
{
    TestImportProject project;
    std::filesystem::path dats;
    GamesConfig* config = nullptr;
    RetroSystem* snes = nullptr;
    RetroSystem* mame = nullptr;

    explicit Fixture(const std::string& name) : project(name), dats(project.Root() / "dats")
    {
        std::filesystem::create_directories(dats);
        snes = project.AddSystem("snes");
        mame = project.AddSystem("mame");
        for (const auto& child : project.Document().Root()->Children())
        {
            if (dynamic_cast<GamesData*>(child.get()) == nullptr)
                continue;
            for (const auto& item : child->Children())
            {
                if (auto* found = dynamic_cast<GamesConfig*>(item.get()))
                    config = found;
            }
        }
        REQUIRE(config != nullptr);
    }

    void UseDatPaths(const std::vector<std::string>& paths) { TestValues::SetStrings(*config, "DatPaths", paths); }
    void UseLibretro(const std::string& path) { TestValues::SetText(*config, "LibretroDatabasePath", path); }
    std::string Dats() const { return dats.string(); }

    // A game with a ROM file name as the scanner names it (the default name is the file name without its extension).
    RetroGame* Game(RetroSystem* system, const std::string& stem, std::uint64_t id, const std::string& extension = ".sfc")
    {
        RetroGame* game = project.AddGame(system, stem, "./" + stem + extension);
        game->SetSha1(TestDatFiles::Sha1(id));
        game->SetMd5(TestDatFiles::Md5(id));
        game->SetCrc32(TestDatFiles::Crc32(id));
        return game;
    }

    IdentifyResult Run(const std::vector<UniqueId>& systems = {})
    {
        IdentifyRequest request;
        request.systems = systems;
        return IdentifyService::Run(project.Document(), project.Stack(), request, project.Table());
    }
};

TestDatEntry ByAll(const std::string& name, std::uint64_t id)
{
    TestDatEntry entry;
    entry.name = name;
    entry.sha1 = TestDatFiles::Sha1(id);
    entry.md5 = TestDatFiles::Md5(id);
    entry.crc32 = TestDatFiles::Crc32(id);
    return entry;
}

struct Watcher : SignalReceiver
{
    bool finished = false;
    int progressCount = 0;
    IdentifyResult result;
    void OnFinished(const IdentifyResult& value)
    {
        finished = true;
        result = value;
    }
    void OnProgress(const ImportProgress&) { ++progressCount; }
};

} // namespace

TEST_CASE("Identify Games names the games by SHA-1, MD5 and CRC-32 and replaces the file name")
{
    Fixture f("IdentifyBasic");
    RetroGame* bySha = f.Game(f.snes, "alpha", 1);
    RetroGame* byMd5 = f.Game(f.snes, "beta", 2);
    byMd5->SetSha1("");
    RetroGame* byCrc = f.Game(f.snes, "Gamma (USA)", 3);
    byCrc->SetSha1("");
    byCrc->SetMd5("");
    RetroGame* crcWrongName = f.Game(f.snes, "delta", 4);
    crcWrongName->SetSha1("");
    crcWrongName->SetMd5("");
    RetroGame* noHashes = f.project.AddGame(f.snes, "epsilon", "./epsilon.sfc");
    RetroGame* unlisted = f.Game(f.snes, "zeta", 99);
    // The DAT: ROMs keep region and revision tags in the name.
    TestDatEntry onlySha = ByAll("Alpha Adventure (USA) (Rev 1)", 1);
    TestDatEntry onlyMd5;
    onlyMd5.name = "Beta Battle (Europe)";
    onlyMd5.md5 = TestDatFiles::Md5(2);
    TestDatEntry onlyCrc;
    onlyCrc.name = "Gamma (USA)";
    onlyCrc.crc32 = TestDatFiles::Crc32(3);
    TestDatEntry onlyCrcOtherName;
    onlyCrcOtherName.name = "Some Other Title";
    onlyCrcOtherName.crc32 = TestDatFiles::Crc32(4);
    TestDatFiles::WriteXml(f.dats / "snes.dat", "Example SNES", {onlySha, onlyMd5, onlyCrc, onlyCrcOtherName});
    f.UseDatPaths({f.Dats()});
    f.project.Save();

    const IdentifyResult result = f.Run();
    INFO(result.SummaryText());
    REQUIRE_FALSE(result.failed);
    CHECK(result.gamesLooked == 6);
    CHECK(result.known == 3);
    CHECK(result.unknown == 2); // delta (a CRC-32 whose name does not agree) and zeta (listed nowhere)
    CHECK(result.withoutHashes == 1);
    CHECK(result.renamed == 2); // Gamma already has the name
    CHECK(result.filesRead == 1);
    CHECK(result.entriesSeen == 4);

    CHECK(bySha->Name() == "Alpha Adventure (USA) (Rev 1)");
    CHECK(bySha->IdentifiedName() == "Alpha Adventure (USA) (Rev 1)");
    CHECK(bySha->IdentifiedBy() == "Example SNES");
    CHECK(bySha->DumpStatus() == DumpStatus::Known);
    CHECK(byMd5->Name() == "Beta Battle (Europe)");
    CHECK(byCrc->Name() == "Gamma (USA)");
    CHECK(byCrc->DumpStatus() == DumpStatus::Known);
    CHECK(crcWrongName->Name() == "delta");
    CHECK(crcWrongName->DumpStatus() == DumpStatus::Unknown);
    CHECK(crcWrongName->IdentifiedName().empty());
    CHECK(unlisted->DumpStatus() == DumpStatus::Unknown);
    CHECK(noHashes->DumpStatus() == DumpStatus::NotChecked);
    CHECK(noHashes->Name() == "epsilon");
    // The new name is recorded as coming from a DAT, so that an import does not put the file name back.
    bool recorded = false;
    for (const auto& [field, origin] : bySha->MetadataOrigins())
        recorded = recorded || (field == "Name" && origin == MetadataOrigin::Identified);
    CHECK(recorded);
    CHECK(f.project.Stack().Count() == 1);
    CHECK(f.project.Document().IsDirty());
}

TEST_CASE("Both DAT forms identify the same way, and hash text in any case matches")
{
    Fixture f("IdentifyForms");
    RetroGame* a = f.Game(f.snes, "one", 10);
    RetroGame* b = f.Game(f.snes, "two", 11);
    a->SetSha1("ABCDEF" + TestDatFiles::Sha1(10).substr(6)); // a gamelist may write upper case
    TestDatEntry first = ByAll("First Title", 10);
    first.sha1 = "ABCDEF" + first.sha1.substr(6);
    TestDatFiles::WriteXml(f.dats / "a.dat", "XML One", {first});
    TestDatFiles::WriteText(f.dats / "b.dat", "Text Two", {ByAll("Second Title", 11)});
    f.UseDatPaths({f.Dats()});
    const IdentifyResult result = f.Run();
    INFO(result.SummaryText());
    CHECK(a->Name() == "First Title");
    CHECK(a->IdentifiedBy() == "XML One");
    CHECK(b->Name() == "Second Title");
    CHECK(b->IdentifiedBy() == "Text Two");
}

TEST_CASE("The user's DAT files win over the libretro database, a stronger hash over a weaker, the first file by path among equals")
{
    Fixture f("IdentifyPrecedence");
    RetroGame* g1 = f.Game(f.snes, "g1", 1);
    RetroGame* g2 = f.Game(f.snes, "g2", 2);
    RetroGame* g3 = f.Game(f.snes, "g3", 3);
    RetroGame* g4 = f.Game(f.snes, "g4", 4);
    const std::filesystem::path user = f.project.Root() / "user";
    const std::filesystem::path libretro = f.project.Root() / "libretro";
    // g1: both name it, the user's wins.
    TestDatFiles::WriteXml(user / "u.dat", "User DAT", {ByAll("G1 From User", 1)});
    TestDatFiles::WriteText(libretro / "dat" / "l.dat", "Libretro DAT", {ByAll("G1 From Libretro", 1), ByAll("G2 From Libretro", 2)});
    // g2: only the libretro database knows it.
    // g3: in one group, file "b" knows it by SHA-1 and file "a" only by MD5: the SHA-1 wins although "a" sorts first.
    TestDatEntry md5Only;
    md5Only.name = "G3 By Md5";
    md5Only.md5 = TestDatFiles::Md5(3);
    TestDatEntry shaOnly;
    shaOnly.name = "G3 By Sha1";
    shaOnly.sha1 = TestDatFiles::Sha1(3);
    TestDatFiles::WriteXml(user / "sub" / "a.dat", "Sub A", {md5Only});
    TestDatFiles::WriteXml(user / "sub" / "b.dat", "Sub B", {shaOnly});
    // g4: the same strength in two files: the first by path wins.
    TestDatFiles::WriteXml(user / "sub" / "c.dat", "Sub C", {ByAll("G4 From C", 4)});
    TestDatFiles::WriteXml(user / "sub" / "a2.dat", "Sub A2", {ByAll("G4 From A2", 4)});
    f.UseDatPaths({user.string()});
    f.UseLibretro(libretro.string());
    const IdentifyResult result = f.Run();
    INFO(result.SummaryText());
    CHECK(g1->Name() == "G1 From User");
    CHECK(g1->IdentifiedBy() == "User DAT");
    CHECK(g2->Name() == "G2 From Libretro");
    CHECK(g2->IdentifiedBy() == "Libretro DAT");
    CHECK(g3->Name() == "G3 By Sha1");
    CHECK(g4->Name() == "G4 From A2");
    CHECK(result.filesFound == 6);
}

TEST_CASE("The libretro database folder is searched for .dat files and leaves out rdb, cht, cursors and scripts")
{
    Fixture f("IdentifyLibretro");
    RetroGame* a = f.Game(f.snes, "a", 1);
    RetroGame* b = f.Game(f.snes, "b", 2);
    RetroGame* c = f.Game(f.snes, "c", 3);
    RetroGame* d = f.Game(f.snes, "d", 4);
    const std::filesystem::path root = f.project.Root() / "libretro-database";
    TestDatFiles::WriteText(root / "metadat" / "no-intro" / "x.dat", "Meta", {ByAll("A Meta", 1)});
    TestDatFiles::WriteText(root / "dat" / "y.dat", "Dat", {ByAll("B Dat", 2)});
    TestDatFiles::WriteText(root / "rdb" / "z.dat", "Rdb", {ByAll("C Rdb", 3)});
    TestDatFiles::WriteText(root / "cht" / "z.dat", "Cht", {ByAll("D Cht", 4)});
    TestDatFiles::WriteText(root / "dat" / "notes.txt", "Txt", {ByAll("D Txt", 4)});
    f.UseLibretro("libretro-database"); // relative: to the project folder
    const IdentifyResult result = f.Run();
    INFO(result.SummaryText());
    CHECK(result.filesFound == 2);
    CHECK(a->Name() == "A Meta");
    CHECK(b->Name() == "B Dat");
    CHECK(c->DumpStatus() == DumpStatus::Unknown);
    CHECK(d->DumpStatus() == DumpStatus::Unknown);
}

TEST_CASE("Arcade games are found by the base name of the ROM file against the set name, and only arcade games")
{
    Fixture f("IdentifyArcade");
    RetroGame* sf = f.project.AddGame(f.mame, "sf2", "./sf2.zip");
    RetroGame* missing = f.project.AddGame(f.mame, "zzz", "./zzz.zip");
    RetroGame* noRom = f.project.AddGame(f.mame, "noRomGame", "");
    // A console game whose file is called like a set, with hashes that match nothing.
    RetroGame* console = f.Game(f.snes, "sf2", 77);
    TestDatEntry set;
    set.name = "sf2";
    set.description = "Made-up Fighter II: The Test";
    TestDatFiles::WriteXml(f.dats / "mame.dat", "Example MAME", {set}, true);
    f.UseDatPaths({f.dats.string()});
    const IdentifyResult result = f.Run();
    INFO(result.SummaryText());
    CHECK(sf->Name() == "Made-up Fighter II: The Test");
    CHECK(sf->IdentifiedName() == "Made-up Fighter II: The Test");
    CHECK(sf->DumpStatus() == DumpStatus::Known);
    CHECK(missing->DumpStatus() == DumpStatus::Unknown);
    CHECK(noRom->DumpStatus() == DumpStatus::NotChecked);
    CHECK(console->Name() == "sf2");
    CHECK(console->DumpStatus() == DumpStatus::Unknown);
}

TEST_CASE("A name is replaced only while it is still the file name; typed and scraped names stay")
{
    Fixture f("IdentifyNameRule");
    RetroGame* plain = f.Game(f.snes, "plain", 1);
    RetroGame* typed = f.Game(f.snes, "typed", 2);
    typed->MetadataOriginsMutable().emplace_back("Name", MetadataOrigin::User);
    RetroGame* scraped = f.Game(f.snes, "scraped", 3);
    scraped->MetadataOriginsMutable().emplace_back("Name", MetadataOrigin::Scraped);
    // The name is not the file name, though its origin says nothing: a gamelist name or a typed one the origin does not record.
    RetroGame* listed = f.Game(f.snes, "listed", 4);
    listed->SetName("A Name From A Gamelist");
    // The user typed the file name itself.
    RetroGame* userSameAsFile = f.Game(f.snes, "same", 5);
    userSameAsFile->MetadataOriginsMutable().emplace_back("Name", MetadataOrigin::User);
    std::vector<TestDatEntry> entries;
    for (std::uint64_t i = 1; i <= 5; ++i)
        entries.push_back(ByAll("Canonical " + std::to_string(i), i));
    TestDatFiles::WriteText(f.dats / "a.dat", "Names", entries);
    f.UseDatPaths({f.Dats()});
    const IdentifyResult result = f.Run();
    INFO(result.SummaryText());
    CHECK(plain->Name() == "Canonical 1");
    CHECK(typed->Name() == "typed");
    CHECK(scraped->Name() == "scraped");
    CHECK(listed->Name() == "A Name From A Gamelist");
    CHECK(userSameAsFile->Name() == "same");
    // They are identified all the same.
    for (RetroGame* game : {plain, typed, scraped, listed, userSameAsFile})
        CHECK(game->DumpStatus() == DumpStatus::Known);
    CHECK(typed->IdentifiedName() == "Canonical 2");
    CHECK(result.renamed == 1);
    CHECK(result.namesKept == 3); // typed, scraped, typed-as-file-name
    CHECK(result.known == 5);
}

TEST_CASE("A second run plans nothing, adds no undo step and leaves the project clean")
{
    Fixture f("IdentifyRepeat");
    f.Game(f.snes, "one", 1);
    f.Game(f.snes, "two", 2);
    f.project.AddGame(f.snes, "three", "./three.sfc");
    f.project.AddGame(f.mame, "sf2", "./sf2.zip");
    TestDatEntry set;
    set.name = "sf2";
    set.description = "Made-up Fighter";
    TestDatFiles::WriteXml(f.dats / "a.dat", "A", {ByAll("Title One", 1), set});
    f.UseDatPaths({f.Dats()});
    f.project.Save();
    const IdentifyResult first = f.Run();
    CHECK(first.gamesChanged == 3);
    CHECK(f.project.Stack().Count() == 1);
    f.project.Save();
    const IdentifyResult second = f.Run();
    INFO(second.SummaryText());
    CHECK(second.gamesChanged == 0);
    CHECK(second.known == first.known);
    CHECK(second.unknown == first.unknown);
    CHECK(f.project.Stack().Count() == 1);
    CHECK_FALSE(f.project.Document().IsDirty());
}

TEST_CASE("One undo step brings back the names, the identification and the origins; redo does it again")
{
    Fixture f("IdentifyUndo");
    f.Game(f.snes, "one", 1);
    f.Game(f.snes, "two", 2);
    f.Game(f.snes, "unlisted", 50);
    f.project.AddGame(f.mame, "sf2", "./sf2.zip");
    TestDatEntry set;
    set.name = "sf2";
    set.description = "Made-up Fighter";
    TestDatFiles::WriteXml(f.dats / "a.dat", "A", {ByAll("Title One", 1), ByAll("Title Two", 2), set});
    f.UseDatPaths({f.Dats()});
    const std::filesystem::path before = f.project.SaveSnapshot("IdentifyUndoBefore");
    const IdentifyResult result = f.Run();
    REQUIRE(result.gamesChanged == 4);
    CHECK(f.project.Game("snes", "Title One") != nullptr);
    REQUIRE(f.project.Stack().Count() == 1);
    f.project.Stack().Undo();
    CHECK(f.project.Game("snes", "one") != nullptr);
    CHECK(f.project.Game("snes", "Title One") == nullptr);
    CHECK(f.project.Game("snes", "unlisted")->DumpStatus() == DumpStatus::NotChecked);
    CHECK(f.project.Game("snes", "one")->IdentifiedBy().empty());
    CHECK(f.project.Game("snes", "one")->MetadataOrigins().empty());
    GDDocument copy("Copy");
    CHECK(f.project.DifferenceFrom(before, copy).empty());
    f.project.Stack().Redo();
    CHECK(f.project.Game("snes", "Title Two") != nullptr);
    CHECK(f.project.Game("snes", "unlisted")->DumpStatus() == DumpStatus::Unknown);
}

TEST_CASE("Two ROMs that identify to the same name both get it; the count says so")
{
    Fixture f("IdentifyDuplicates");
    RetroGame* a = f.Game(f.snes, "copy one", 1);
    RetroGame* b = f.Game(f.snes, "copy two", 1); // the same dump in two files
    RetroGame* other = f.Game(f.snes, "other", 2);
    other->SetName("Canonical Name"); // a game already called like the identified one
    other->SetSha1("");
    other->SetMd5("");
    other->SetCrc32("");
    TestDatFiles::WriteXml(f.dats / "a.dat", "Dup", {ByAll("Canonical Name", 1)});
    f.UseDatPaths({f.Dats()});
    const IdentifyResult result = f.Run();
    INFO(result.SummaryText());
    CHECK(a->Name() == "Canonical Name");
    CHECK(b->Name() == "Canonical Name");
    CHECK(result.renamed == 2);
    CHECK(result.duplicateNames == 2);
    CHECK(result.skipped == 0);
    CHECK(f.project.GameCount("snes") == 3);
}

TEST_CASE("A later import leaves an identified name alone; so does Update Metadata")
{
    Fixture f("IdentifyThenImport");
    f.project.AddFolder("Share", "files/share", true, true);
    for (const char* file : {"alpha.sfc", "beta.sfc"})
        TestImportProject::WriteFile(f.project.FilesRoot() / "share" / "roms" / "snes" / file);
    REQUIRE(f.project.Run(f.project.Request(ImportCommandKind::ImportData)).applied.created == 2);
    RetroGame* alpha = f.project.Game("snes", "alpha");
    REQUIRE(alpha != nullptr);
    alpha->SetSha1(TestDatFiles::Sha1(1));
    TestDatFiles::WriteXml(f.dats / "a.dat", "A", {ByAll("Alpha Adventure (USA)", 1)});
    f.UseDatPaths({f.Dats()});
    f.project.Save();
    REQUIRE(f.Run().gamesChanged == 1);
    REQUIRE(f.project.Game("snes", "Alpha Adventure (USA)") != nullptr);
    f.project.Save();

    const ImportResult again = f.project.Run(f.project.Request(ImportCommandKind::ImportData));
    INFO(again.SummaryText());
    CHECK(again.applied.created == 0);
    CHECK(again.applied.updated == 0);
    CHECK(f.project.GameCount("snes") == 2);
    CHECK(f.project.Game("snes", "Alpha Adventure (USA)") != nullptr);
    CHECK(f.project.Game("snes", "alpha") == nullptr);
    const ImportResult metadata = f.project.Run(f.project.Request(ImportCommandKind::UpdateMetadata));
    CHECK(metadata.applied.updated == 0);
    CHECK(f.project.Game("snes", "Alpha Adventure (USA)") != nullptr);
    CHECK_FALSE(f.project.Document().IsDirty());
}

TEST_CASE("A name this tool set is replaced when another DAT names the ROM differently; one the user changed since is not")
{
    Fixture f("IdentifyRename");
    RetroGame* game = f.Game(f.snes, "one", 1);
    TestDatFiles::WriteXml(f.dats / "a.dat", "First", {ByAll("First Name", 1)});
    f.UseDatPaths({f.dats.string()});
    REQUIRE(f.Run().renamed == 1);
    CHECK(game->Name() == "First Name");
    // The DAT is replaced by a corrected one.
    std::filesystem::remove(f.dats / "a.dat");
    TestDatFiles::WriteXml(f.dats / "a.dat", "Corrected", {ByAll("Corrected Name", 1)});
    CHECK(f.Run().renamed == 1);
    CHECK(game->Name() == "Corrected Name");
    CHECK(game->IdentifiedBy() == "Corrected");
    // The user renames it: from now on it is theirs.
    auto rename = GDRenameCommand::Create(*game, "My Own Name");
    REQUIRE(rename.has_value());
    f.project.Stack().Execute(std::move(*rename));
    std::filesystem::remove(f.dats / "a.dat");
    TestDatFiles::WriteXml(f.dats / "a.dat", "Third", {ByAll("Third Name", 1)});
    const IdentifyResult result = f.Run();
    CHECK(result.renamed == 0);
    CHECK(game->Name() == "My Own Name");
    CHECK(game->IdentifiedName() == "Third Name");
    CHECK(game->IdentifiedBy() == "Third");
}

TEST_CASE("Only the wanted systems are identified")
{
    Fixture f("IdentifyScope");
    RetroGame* a = f.Game(f.snes, "one", 1);
    RetroSystem* nes = f.project.AddSystem("nes");
    RetroGame* b = f.Game(nes, "two", 2, ".nes");
    TestDatFiles::WriteXml(f.dats / "a.dat", "A", {ByAll("Title One", 1), ByAll("Title Two", 2)});
    f.UseDatPaths({f.Dats()});
    const IdentifyResult result = f.Run({nes->Id()});
    CHECK(result.gamesLooked == 1);
    CHECK(b->Name() == "Title Two");
    CHECK(a->Name() == "one");
    CHECK(a->DumpStatus() == DumpStatus::NotChecked);
    IdentifyRequest request;
    request.systems.push_back(UniqueId(0x999));
    const IdentifyResult failed = IdentifyService::Run(f.project.Document(), f.project.Stack(), request, f.project.Table());
    CHECK(failed.failed);
}

TEST_CASE("Without DAT settings the command fails with a clear message and changes nothing")
{
    Fixture f("IdentifyNoSettings");
    f.Game(f.snes, "one", 1);
    f.project.Save();
    const IdentifyResult result = f.Run();
    CHECK(result.failed);
    CHECK(result.SummaryText().find("DatPaths") != std::string::npos);
    CHECK(f.project.Stack().Count() == 0);
    CHECK_FALSE(f.project.Document().IsDirty());
}

TEST_CASE("Unreadable, damaged and foreign files are counted and reported, and do not stop the rest")
{
    Fixture f("IdentifyProblems");
    RetroGame* game = f.Game(f.snes, "one", 1);
    TestDatFiles::WriteXml(f.dats / "good.dat", "Good", {ByAll("Title One", 1)});
    TestDatFiles::WriteRaw(f.dats / "notes.xml", "<gameList><game><path>./a.sfc</path></game></gameList>");
    TestDatFiles::WriteRaw(f.dats / "damaged.dat", "clrmamepro ( name \"Damaged\" )\ngame ( rom ( name x ) )\ngame ( name \"Cut off\" rom ( name y");
    TestDatFiles::WriteRaw(f.dats / "empty.dat", "");
    f.UseDatPaths({f.Dats(), (f.project.Root() / "does-not-exist.dat").string()});
    const IdentifyResult result = f.Run();
    INFO(result.SummaryText());
    CHECK(game->Name() == "Title One");
    CHECK(result.filesFound == 4);
    CHECK(result.filesRead == 2);
    CHECK(result.filesNotDat == 2);
    CHECK(result.malformedEntries == 2);
    CHECK(result.problems.size() >= 2); // the damaged file and the missing path
    CHECK(result.SummaryText().find("damaged") != std::string::npos);
}

TEST_CASE("The runner applies in slices as one undo step and reports progress")
{
    Fixture f("IdentifyRunnerSlices");
    std::vector<TestDatEntry> entries;
    for (std::uint64_t i = 1; i <= 60; ++i)
    {
        f.Game(f.snes, "game " + std::to_string(i), i);
        entries.push_back(ByAll("Title " + std::to_string(i), i));
    }
    TestDatFiles::WriteXml(f.dats / "a.dat", "A", entries);
    f.UseDatPaths({f.Dats()});
    GDMainThreadQueue queue;
    GDWorkerPool pool(queue, 4);
    IdentifyRunner runner(pool, queue, f.project.Document(), f.project.Stack(), IdentifyRequest{}, f.project.Table());
    runner.SetSliceBudget(std::chrono::milliseconds(0));
    Watcher watcher;
    runner.Finished.Connect(&watcher, &Watcher::OnFinished);
    runner.ProgressChanged.Connect(&watcher, &Watcher::OnProgress);
    runner.Start();
    REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
    CHECK(watcher.result.gamesChanged == 60);
    CHECK(watcher.progressCount > 60);
    CHECK(f.project.Stack().Count() == 1);
    CHECK(runner.Progress().phase == ImportProgress::Phase::Done);
    f.project.Stack().Undo();
    CHECK(f.project.Game("snes", "game 1") != nullptr);
}

TEST_CASE("Cancel at any point leaves the project unchanged and not dirty")
{
    for (int round = 0; round < 25; ++round)
    {
        Fixture f("IdentifyRunnerCancel");
        std::vector<TestDatEntry> entries;
        for (std::uint64_t i = 1; i <= 200; ++i)
        {
            f.Game(f.snes, "game " + std::to_string(i), i);
            entries.push_back(ByAll("Title " + std::to_string(i), i));
        }
        for (int file = 0; file < 8; ++file)
            TestDatFiles::WriteText(f.dats / ("f" + std::to_string(file) + ".dat"), "F", entries);
        f.UseDatPaths({f.Dats()});
        f.project.Save();
        GDMainThreadQueue queue;
        GDWorkerPool pool(queue, 2);
        IdentifyRunner runner(pool, queue, f.project.Document(), f.project.Stack(), IdentifyRequest{}, f.project.Table());
        runner.SetSliceBudget(std::chrono::milliseconds(0));
        Watcher watcher;
        runner.Finished.Connect(&watcher, &Watcher::OnFinished);
        runner.Start();
        // Let it run for a number of turns that depends on the round, then cancel.
        for (int turn = 0; turn < round * 3 && !watcher.finished; ++turn)
        {
            queue.Drain();
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
        runner.Cancel();
        REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
        if (watcher.result.cancelled)
        {
            CHECK(f.project.Stack().Count() == 0);
            CHECK_FALSE(f.project.Document().IsDirty());
            CHECK(f.project.Game("snes", "game 1") != nullptr);
            CHECK(f.project.Game("snes", "game 1")->IdentifiedBy().empty());
        }
        else
        {
            // Too late to cancel: it finished normally, as one undo step.
            CHECK(f.project.Stack().Count() == 1);
        }
    }
}

TEST_CASE("Destroying the runner at any point is safe and leaves the project unchanged")
{
    for (int round = 0; round < 25; ++round)
    {
        Fixture f("IdentifyRunnerDestroy");
        std::vector<TestDatEntry> entries;
        for (std::uint64_t i = 1; i <= 100; ++i)
        {
            f.Game(f.snes, "game " + std::to_string(i), i);
            entries.push_back(ByAll("Title " + std::to_string(i), i));
        }
        TestDatFiles::WriteXml(f.dats / "a.dat", "A", entries);
        f.UseDatPaths({f.Dats()});
        f.project.Save();
        GDMainThreadQueue queue;
        GDWorkerPool pool(queue, 2);
        {
            IdentifyRunner runner(pool, queue, f.project.Document(), f.project.Stack(), IdentifyRequest{}, f.project.Table());
            runner.SetSliceBudget(std::chrono::milliseconds(0));
            runner.Start();
            for (int turn = 0; turn < round * 2 && !runner.IsFinished(); ++turn)
            {
                queue.Drain();
                std::this_thread::sleep_for(std::chrono::microseconds(200));
            }
            if (runner.IsFinished())
                continue;
        }
        pool.Shutdown();
        queue.Drain();
        CHECK(f.project.Stack().Count() == 0);
        CHECK_FALSE(f.project.Document().IsDirty());
        CHECK(f.project.Game("snes", "game 1") != nullptr);
    }
}

TEST_CASE("Many runs on the pool, repeated, give the same answer every time")
{
    for (int round = 0; round < 10; ++round)
    {
        Fixture f("IdentifyRunnerLoop");
        std::vector<TestDatEntry> entries;
        for (std::uint64_t i = 1; i <= 150; ++i)
        {
            f.Game(f.snes, "game " + std::to_string(i), i);
            entries.push_back(ByAll("Title " + std::to_string(i), i));
        }
        for (int file = 0; file < 6; ++file)
        {
            std::vector<TestDatEntry> part(entries.begin() + file * 25, entries.begin() + file * 25 + 25);
            if (file % 2 == 0)
                TestDatFiles::WriteXml(f.dats / ("f" + std::to_string(file) + ".dat"), "File " + std::to_string(file), part);
            else
                TestDatFiles::WriteText(f.dats / ("f" + std::to_string(file) + ".dat"), "File " + std::to_string(file), part);
        }
        f.UseDatPaths({f.Dats()});
        GDMainThreadQueue queue;
        GDWorkerPool pool(queue, 1 + static_cast<std::size_t>(round % 4));
        IdentifyRunner runner(pool, queue, f.project.Document(), f.project.Stack(), IdentifyRequest{}, f.project.Table());
        Watcher watcher;
        runner.Finished.Connect(&watcher, &Watcher::OnFinished);
        runner.Start();
        REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
        CHECK(watcher.result.known == 150);
        CHECK(watcher.result.filesRead == 6);
        CHECK(f.project.Game("snes", "Title 150") != nullptr);
        CHECK(f.project.Game("snes", "Title 150")->IdentifiedBy() == "File 5");
    }
}
