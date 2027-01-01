// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "GDWorkerPool.h"
#include "Hashing/ChecksumListWriter.h"
#include "Hashing/RomHasher.h"
#include "Hashing/SourceChecksumLook.h"
#include "Hashing/SourceChecksumRunner.h"
#include "Import/ImportSnapshotBuilder.h"
#include "MemoryReadSource.h"
#include "StringUtil.h"
#include "Support/TestBytes.h"
#include "Support/TestImportProject.h"
#include "Support/TestMainThread.h"
#include "Support/TestZipWriter.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;
namespace fs = std::filesystem;

namespace
{

constexpr fs::perms WriteBits = fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write;

std::string Read(const fs::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
}

// Every file below a folder, relative.
std::set<std::string> Files(const fs::path& root)
{
    std::set<std::string> files;
    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(root))
    {
        if (entry.is_regular_file())
            files.insert(entry.path().lexically_relative(root).generic_string());
    }
    return files;
}

std::string Md5Of(const std::string& content)
{
    const std::vector<std::byte> bytes = TestBytes::FromText(content);
    MemoryReadSource source(bytes);
    const auto hash = RomHasher::Hash(source, "x.bin");
    REQUIRE(hash.has_value());
    return StringUtil::ToUpperAscii(hash->hashes.md5);
}

std::string List(const std::vector<std::string>& paths)
{
    std::string text = "<?xml version=\"1.0\"?>\r\n<gameList>\r\n";
    for (const std::string& path : paths)
        text += "\t<game>\r\n\t\t<path>" + path + "</path>\r\n\t</game>\r\n";
    return text + "</gameList>\r\n";
}

struct Fixture
{
    TestImportProject project{"Checksums"};
    fs::path share = project.FilesRoot() / "share";
    fs::path roms = share / "roms";
    RetroFolderSource* source = project.AddFolder("Share", "files/share", true, false);

    void Rom(const std::string& relative, const std::string& content) { TestImportProject::WriteText(roms / relative, content); }
    void Zip(const std::string& relative, const std::string& content)
    {
        const std::vector<std::byte> zip = TestZipWriter::SingleEntry("inner.sfc", TestBytes::FromText(content));
        std::ofstream stream(roms / relative, std::ios::binary);
        stream.write(reinterpret_cast<const char*>(zip.data()), static_cast<std::streamsize>(zip.size()));
    }
    ImportSourceInfo Info() { return ImportSnapshotBuilder::SourcesOf(project.Document()).front(); }
    std::shared_ptr<const ChecksumPlan> Look() { return std::make_shared<const ChecksumPlan>(SourceChecksumLook::Look(Info(), {"mame"})); }
};

// Runs a runner to its end; may cancel when a system starts.
class Run : public SignalReceiver
{
public:
    Run(Fixture& f, std::shared_ptr<const ChecksumPlan> plan, std::string cancelAt = {}) : m_cancelAt(std::move(cancelAt))
    {
        std::set<std::string> systems;
        for (const ChecksumSystem& system : plan->systems)
            systems.insert(system.folderName);
        GDWorkerPool pool(m_queue);
        SourceChecksumRunner runner(pool, std::move(plan), systems, f.project.Root());
        m_runner = &runner;
        runner.Finished.Connect(this, &Run::OnFinished);
        runner.ProgressChanged.Connect(this, &Run::OnProgress);
        runner.Start();
        REQUIRE(TestMainThread::DrainUntil(m_queue, &m_done));
    }
    ChecksumResult result;

private:
    void OnProgress(const ImportProgress& progress)
    {
        if (!m_cancelAt.empty() && progress.label == "Hashing " + m_cancelAt)
            m_runner->Cancel();
    }
    void OnFinished(const ChecksumResult& finished)
    {
        result = finished;
        m_done = true;
    }

    GDMainThreadQueue m_queue;
    SourceChecksumRunner* m_runner = nullptr;
    std::string m_cancelAt;
    bool m_done = false;
};

} // namespace

TEST_CASE("Checksums: the look counts what is to fill and what is left out, and writes nothing")
{
    Fixture f;
    f.Rom("snes/a.sfc", "a");
    f.Rom("snes/disc.m3u", "a.sfc");
    f.Rom("snes/Game.daphne/x.txt", "x");
    f.Rom("snes/sub.sfc/x.txt", "x");
    f.Rom("mame/set.zip", "m");
    TestImportProject::WriteText(f.roms / "snes" / "gamelist.xml", List({"./a.sfc", "./gone.sfc", "./disc.m3u", "./Game.daphne", "./sub.sfc", "../mame/set.zip", "./a.sfc"}));
    TestImportProject::WriteText(f.roms / "mame" / "gamelist.xml", List({"./set.zip"}));
    TestImportProject::WriteText(f.roms / "nes" / "gamelist.xml", "<gameList><game></gameList>");
    const std::set<std::string> before = Files(f.share);

    const auto plan = f.Look();
    CHECK(plan->error.empty());
    REQUIRE(plan->systems.size() == 2);
    const ChecksumSystem& snes = plan->systems[1];
    CHECK(snes.folderName == "snes");
    CHECK(snes.games == 7);
    CHECK(snes.missing == 7);
    CHECK(snes.wanted.size() == 2);
    CHECK(snes.requests.size() == 1);
    CHECK(snes.leftOut.at("missing on disk") == 1);
    CHECK(snes.leftOut.at("only names other files") == 2);
    CHECK(snes.leftOut.at("a folder") == 1);
    CHECK(snes.leftOut.at("outside the system folder") == 1);
    CHECK(plan->systems[0].leftOut.at("arcade system") == 1);
    REQUIRE(plan->problems.size() == 1);
    CHECK(plan->problems[0].system == "nes");
    CHECK(Files(f.share) == before);
}

TEST_CASE("Checksums: the run fills the list, keeps the old one, and adds nothing else to the source")
{
    Fixture f;
    f.Rom("snes/a.sfc", "first");
    fs::create_directories(f.roms / "snes");
    f.Zip("snes/b.zip", "second");
    const fs::path list = f.roms / "snes" / "gamelist.xml";
    TestImportProject::WriteText(list, List({"./a.sfc", "./b.zip"}));
    const std::string old = Read(list);
    std::set<std::string> expected = Files(f.share);

    const Run run(f, f.Look());
    CHECK(run.result.problems.empty());
    REQUIRE(run.result.written.size() == 1);
    CHECK(run.result.written[0].entries == 2);
    const std::string backup = run.result.written[0].backupName;
    CHECK(backup.starts_with("gamelist.xml."));
    CHECK(backup.ends_with(".bak"));
    CHECK(Read(f.roms / "snes" / backup) == old);
    expected.insert("roms/snes/" + backup);
    CHECK(Files(f.share) == expected);
    const std::string written = Read(list);
    CHECK(written.find("<md5>" + Md5Of("first") + "</md5>\r\n") != std::string::npos);
    // The zip with one entry gets the content's hash.
    CHECK(written.find("<md5>" + Md5Of("second") + "</md5>") != std::string::npos);
    CHECK(fs::exists(f.project.Root() / ".retromanager" / "RomIndex"));

    // A second look finds nothing.
    CHECK(f.Look()->ToFill() == 0);
}

TEST_CASE("Checksums: a list changed after the look is left alone")
{
    Fixture f;
    f.Rom("snes/a.sfc", "a");
    const fs::path list = f.roms / "snes" / "gamelist.xml";
    TestImportProject::WriteText(list, List({"./a.sfc"}));
    const auto plan = f.Look();
    const std::string changed = List({"./a.sfc"}) + "<!-- later -->";
    TestImportProject::WriteText(list, changed);
    const std::set<std::string> before = Files(f.share);

    const Run run(f, plan);
    CHECK(run.result.written.empty());
    REQUIRE(run.result.problems.size() == 1);
    CHECK(Read(list) == changed);
    CHECK(Files(f.share) == before);
}

TEST_CASE("Checksums: a file that fails to hash or a damaged zip is reported and the others are written")
{
    Fixture f;
    f.Rom("snes/a.sfc", "a");
    f.Rom("snes/broken.zip", "not a zip");
    f.Rom("snes/gone.sfc", "g");
    const fs::path list = f.roms / "snes" / "gamelist.xml";
    TestImportProject::WriteText(list, List({"./a.sfc", "./broken.zip", "./gone.sfc"}));
    const auto plan = f.Look();
    fs::remove(f.roms / "snes" / "gone.sfc");

    const Run run(f, plan);
    CHECK(run.result.problems.size() == 2);
    REQUIRE(run.result.written.size() == 1);
    CHECK(run.result.written[0].entries == 1);

    // The damaged zip is not remembered, so a second run does not take it from the index.
    const Run again(f, f.Look());
    CHECK(again.result.written.empty());
}

TEST_CASE("Checksums: cancelling keeps the lists already written")
{
    Fixture f;
    f.Rom("nes/a.nes", "a");
    f.Rom("snes/b.sfc", "b");
    TestImportProject::WriteText(f.roms / "nes" / "gamelist.xml", List({"./a.nes"}));
    const fs::path list = f.roms / "snes" / "gamelist.xml";
    TestImportProject::WriteText(list, List({"./b.sfc"}));

    const Run run(f, f.Look(), "snes");
    CHECK(run.result.cancelled);
    REQUIRE(run.result.written.size() == 1);
    CHECK(run.result.written[0].folderName == "nes");
    CHECK(Read(list) == List({"./b.sfc"}));
    CHECK(run.result.SummaryText().find("already written stay") != std::string::npos);
}

TEST_CASE("Checksums: a source marked NeverWriteIntoSource is refused and untouched")
{
    Fixture f;
    f.Rom("snes/a.sfc", "a");
    TestImportProject::WriteText(f.roms / "snes" / "gamelist.xml", List({"./a.sfc"}));
    const auto plan = f.Look();
    f.source->SetNeverWriteIntoSource(true);
    const std::set<std::string> before = Files(f.share);

    const auto refused = f.Look();
    CHECK(refused->error.find("NeverWriteIntoSource") != std::string::npos);
    CHECK(refused->systems.empty());
    auto marked = std::make_shared<ChecksumPlan>(*plan);
    marked->source = f.Info();
    const Run run(f, marked);
    CHECK(run.result.written.empty());
    CHECK(Files(f.share) == before);

    ImportSourceInfo image = f.Info();
    image.neverWriteIntoSource = false;
    image.isImage = true;
    CHECK_FALSE(SourceChecksumLook::Refusal(image).empty());
}

TEST_CASE("Checksums: the writer never writes over a backup or a temporary file, and leaves a read-only list")
{
    Fixture f;
    f.Rom("snes/a.sfc", "a");
    const fs::path list = f.roms / "snes" / "gamelist.xml";
    const std::string old = List({"./a.sfc"});
    TestImportProject::WriteText(list, old);
    const std::vector<GameListHashFill> fills{{0, "0A1B2C3D", ""}};
    const fs::path taken = f.roms / "snes" / "gamelist.xml.20000101-000000.bak";
    TestImportProject::WriteText(taken, "kept");

    const auto written = ChecksumListWriter::Write(list, old, fills, "20000101-000000");
    REQUIRE(written.has_value());
    CHECK(*written == "gamelist.xml.20000101-000000-2.bak");
    CHECK(Read(taken) == "kept");

    TestImportProject::WriteText(list, old);
    TestImportProject::WriteText(f.roms / "snes" / "gamelist.xml.tmp", "mine");
    CHECK_FALSE(ChecksumListWriter::Write(list, old, fills, "20000101-000001").has_value());
    CHECK(Read(list) == old);
    CHECK(Read(f.roms / "snes" / "gamelist.xml.tmp") == "mine");
    fs::remove(f.roms / "snes" / "gamelist.xml.tmp");

    fs::permissions(list, WriteBits, fs::perm_options::remove);
    const auto plan = f.Look();
    CHECK(plan->notWritable);
    CHECK(plan->ToFill() == 0);
    fs::permissions(list, WriteBits, fs::perm_options::add);
}
