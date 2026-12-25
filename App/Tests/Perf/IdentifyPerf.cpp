#include "Perf/IdentifyPerf.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "Data/Games/GamesConfig.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDMainThreadQueue.h"
#include "GDRegistry.h"
#include "GDWorkerPool.h"
#include "Identify/DatFileReader.h"
#include "Identify/IdentifyRunner.h"
#include "Identify/IdentifySnapshotBuilder.h"
#include "Perf/PerfProcess.h"
#include "Perf/PerfTimer.h"
#include "Support/TestFolder.h"
#include "Support/TestNewProject.h"
#include "Systems/RetroSystemTable.h"
#include "XmlDocument.h"

namespace RetroManagerPerf
{

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

constexpr double Megabyte = 1024.0 * 1024.0;

void Report(const std::string& name, double value, const char* unit)
{
    std::printf("%s: %.3f %s\n", name.c_str(), value, unit);
}

void ReportMemory(const char* when)
{
    std::printf("memory %s: working set %.0f MB, private %.0f MB, peak working set %.0f MB\n", when, static_cast<double>(PerfProcess::WorkingSetBytes()) / Megabyte,
                static_cast<double>(PerfProcess::PrivateBytes()) / Megabyte, static_cast<double>(PerfProcess::PeakWorkingSetBytes()) / Megabyte);
}

template <class T>
T* FindChild(const GDItem& parent)
{
    for (const auto& child : parent.Children())
    {
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    }
    return nullptr;
}

std::uint64_t Mix(std::uint64_t x)
{
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

// Made-up hash text of `digits` hex digits from a seed: random-looking, the same for the same seed.
std::string HexOf(std::uint64_t seed, std::size_t digits)
{
    std::string text;
    for (std::uint64_t part = 0; text.size() < digits; ++part)
        text += std::format("{:016x}", Mix(seed * 8 + part));
    text.resize(digits);
    return text;
}

struct Hashes
{
    std::string sha1;
    std::string md5;
    std::string crc;
};

Hashes HashesOf(std::uint64_t id)
{
    return Hashes{HexOf(id * 4 + 1, 40), HexOf(id * 4 + 2, 32), HexOf(id * 4 + 3, 8)};
}

// Seconds and the memory of the phase changes the runner reports.
struct PhaseTimes : SignalReceiver
{
    PerfTimer timer;
    ImportProgress::Phase last = ImportProgress::Phase::Idle;
    double reading = 0.0;
    double planning = 0.0;
    double applying = 0.0;
    double done = 0.0;
    bool finished = false;
    IdentifyResult result;

    void OnProgress(const ImportProgress& progress)
    {
        if (progress.phase == last)
            return;
        last = progress.phase;
        const double now = timer.Seconds();
        if (progress.phase == ImportProgress::Phase::Reading)
            reading = now;
        else if (progress.phase == ImportProgress::Phase::Planning)
            planning = now;
        else if (progress.phase == ImportProgress::Phase::Applying)
            applying = now;
        else if (progress.phase == ImportProgress::Phase::Done)
            done = now;
    }
    void OnFinished(const IdentifyResult& value)
    {
        finished = true;
        result = value;
    }
};

// Runs one identification on this thread's queue; returns the longest main-thread stall (Start, or one Drain).
double RunIdentify(GDWorkerPool& pool, GDMainThreadQueue& queue, GDDocument& document, GDCommandStack& stack, const RetroSystemTable& table, PhaseTimes& times, double& wall,
                   double& startSeconds)
{
    IdentifyRunner runner(pool, queue, document, stack, IdentifyRequest{}, table);
    runner.ProgressChanged.Connect(&times, &PhaseTimes::OnProgress);
    runner.Finished.Connect(&times, &PhaseTimes::OnFinished);
    PerfTimer total;
    times.timer.Restart();
    runner.Start();
    startSeconds = total.Seconds();
    double longest = startSeconds;
    while (!times.finished)
    {
        PerfTimer drain;
        const std::size_t ran = queue.Drain();
        const double seconds = drain.Seconds();
        if (ran != 0)
            longest = std::max(longest, seconds);
        else
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    wall = total.Seconds();
    return longest;
}

void AppendTextEntry(std::string& text, std::uint64_t id, const std::string& name, const Hashes& hashes)
{
    text += std::format("game (\n\tname \"{0}\"\n\tdescription \"{0}\"\n\tregion \"USA\"\n\trom ( name \"{0}.bin\" size {1} crc {2} md5 {3} sha1 {4} )\n)\n\n", name, 65536 + id % 4096,
                        hashes.crc, hashes.md5, hashes.sha1);
}

void AppendXmlEntry(std::string& text, std::uint64_t id, const std::string& name, const Hashes& hashes)
{
    text += std::format("  <game name=\"{0}\">\n    <description>{0}</description>\n    <rom name=\"{0}.bin\" size=\"{1}\" crc=\"{2}\" md5=\"{3}\" sha1=\"{4}\"/>\n  </game>\n", name,
                        65536 + id % 4096, hashes.crc, hashes.md5, hashes.sha1);
}

} // namespace

int IdentifyPhase(int games, int systems, int files, int entries)
{
    const std::filesystem::path assets(RETRO_ASSETS_DIR);
    const std::expected<RetroSystemTable, Error> table = RetroSystemTable::Load(assets / "Data" / "Systems.json");
    if (!table)
    {
        std::fprintf(stderr, "the system table did not load: %s\n", table.error().ToString().c_str());
        return 1;
    }
    TestFolder folder("IdentifyPerf");
    const std::filesystem::path datFolder = folder.Path() / "dats";
    std::filesystem::create_directories(datFolder);

    // The project: games with hashes and the file name as their name, as an import and Compute Hashes leave them.
    PerfTimer generate;
    GDDocument document("IdentifyPerf");
    document.SetPath(folder.Path() / "Perf.rmproj");
    if (!document.SetRoot(TestNewProject::Create(document)))
        return 1;
    GDItem* systemsItem = FindChild<RetroSystems>(*FindChild<GamesData>(*document.Root()));
    const int perSystem = games / systems;
    int made = 0;
    for (const RetroSystemInfo& info : table->Systems())
    {
        if (made == systems)
            break;
        if (info.isArcade)
            continue;
        auto system = GDRegistry::Instance().Create<RetroSystem>(CreateMode::New);
        system->SetName(info.id);
        system->SetSystem(info.id);
        system->SetIsIncluded(true);
        RetroSystem* raw = system.get();
        (void)systemsItem->AddChild(std::move(system));
        const std::string extension = info.extensions.empty() ? std::string(".sfc") : info.extensions.front();
        for (int i = 0; i < perSystem; ++i)
        {
            const std::uint64_t id = static_cast<std::uint64_t>(made) * static_cast<std::uint64_t>(perSystem) + static_cast<std::uint64_t>(i);
            auto game = GDRegistry::Instance().Create<RetroGame>(CreateMode::New);
            game->SetName(std::format("Game {}", id));
            game->SetRomPath(std::format("./Game {}{}", id, extension));
            game->SetIsIncluded(true);
            const Hashes hashes = HashesOf(id);
            game->SetSha1(hashes.sha1);
            game->SetMd5(hashes.md5);
            game->SetCrc32(hashes.crc);
            (void)raw->AddChild(std::move(game));
        }
        ++made;
    }
    const std::uint64_t totalGames = static_cast<std::uint64_t>(made) * static_cast<std::uint64_t>(perSystem);

    // The DAT files: every fifth game is in none of them; the rest is spread over the files, with filler entries (other made-up games)
    // up to `entries` in all. A third of the files are Logiqx XML, the rest the clrmamepro text form.
    std::uint64_t written = 0;
    std::uint64_t bytes = 0;
    std::uint64_t knownEntries = 0;
    const std::uint64_t fillerPerFile = static_cast<std::uint64_t>(std::max(entries, 1)) / static_cast<std::uint64_t>(files);
    for (int file = 0; file < files; ++file)
    {
        const bool xml = file % 3 == 0;
        std::string text = xml ? std::format("<?xml version=\"1.0\"?>\n<datafile>\n  <header>\n    <name>Made-up DAT {}</name>\n  </header>\n", file)
                               : std::format("clrmamepro (\n\tname \"Made-up DAT {}\"\n\tversion 1\n)\n\n", file);
        std::uint64_t perFile = 0;
        for (std::uint64_t id = static_cast<std::uint64_t>(file); id < totalGames; id += static_cast<std::uint64_t>(files))
        {
            if (id % 5 == 4)
                continue;
            const std::string name = std::format("Made-up Title {} (USA) (Rev 1)", id);
            const Hashes hashes = HashesOf(id);
            if (xml)
                AppendXmlEntry(text, id, name, hashes);
            else
                AppendTextEntry(text, id, name, hashes);
            ++perFile;
            ++knownEntries;
        }
        for (std::uint64_t k = perFile; k < fillerPerFile; ++k)
        {
            const std::uint64_t id = 10'000'000ull + static_cast<std::uint64_t>(file) * fillerPerFile + k;
            const std::string name = std::format("Made-up Filler {} (Europe)", id);
            const Hashes hashes = HashesOf(id);
            if (xml)
                AppendXmlEntry(text, id, name, hashes);
            else
                AppendTextEntry(text, id, name, hashes);
        }
        written += std::max(perFile, fillerPerFile);
        if (xml)
            text += "</datafile>\n";
        bytes += text.size();
        std::ofstream(datFolder / std::format("dat{:04}.dat", file), std::ios::binary) << text;
    }
    GamesConfig* config = FindChild<GamesConfig>(*FindChild<GamesData>(*document.Root()));
    config->DatPathsMutable().push_back(datFolder.string());
    Report("generate project and DAT files", generate.Seconds(), "s");
    Report("games", static_cast<double>(totalGames), "games");
    Report("DAT files", static_cast<double>(files), "files");
    Report("DAT entries", static_cast<double>(written), "entries");
    Report("DAT entries that name a game", static_cast<double>(knownEntries), "entries");
    Report("DAT text", static_cast<double>(bytes) / Megabyte, "MB");
    ReportMemory("before identify");

    {
        PerfTimer snapshotTimer;
        const std::expected<IdentifySnapshot, Error> snapshot = IdentifySnapshotBuilder::Build(document, IdentifyRequest{}, *table);
        Report("snapshot of the games (main thread)", snapshotTimer.Seconds(), "s");
        PerfTimer wantedTimer;
        const IdentifyWanted wanted = IdentifySnapshotBuilder::WantedOf(*snapshot);
        Report("keys to look for", wantedTimer.Seconds(), "s");
        Report("keys", static_cast<double>(wanted.sha1.size() + wanted.md5.size() + wanted.crc32.size()), "keys");
    }
    GDMainThreadQueue queue;
    GDWorkerPool pool(queue);
    GDCommandStack stack;
    PhaseTimes first;
    double wall = 0.0;
    double start = 0.0;
    const double stall = RunIdentify(pool, queue, document, stack, *table, first, wall, start);
    Report("identify wall", wall, "s");
    Report("identify start (snapshot, main thread)", start, "s");
    Report("identify find+read ends at", first.planning, "s");
    Report("identify plan ends at", first.applying, "s");
    Report("identify apply", first.result.applySeconds, "s");
    Report("identify read", first.result.readSeconds, "s");
    Report("identify plan", first.result.planSeconds, "s");
    Report("identify longest main-thread stall", stall, "s");
    Report("identified", static_cast<double>(first.result.known), "games");
    Report("unknown", static_cast<double>(first.result.unknown), "games");
    Report("renamed", static_cast<double>(first.result.renamed), "games");
    Report("games changed", static_cast<double>(first.result.gamesChanged), "games");
    Report("entries seen", static_cast<double>(first.result.entriesSeen), "entries");
    Report("files read", static_cast<double>(first.result.filesRead), "files");
    Report("problems", static_cast<double>(first.result.problems.size()), "problems");
    Report("undo steps", static_cast<double>(stack.Count()), "steps");
    ReportMemory("after identify");

    PerfTimer undo;
    stack.Undo();
    Report("undo", undo.Seconds(), "s");
    PerfTimer redo;
    stack.Redo();
    Report("redo", redo.Seconds(), "s");
    stack.MarkSaved(document);
    const bool dirtyBefore = document.IsDirty();

    PhaseTimes repeat;
    const double repeatStall = RunIdentify(pool, queue, document, stack, *table, repeat, wall, start);
    Report("repeat identify wall", wall, "s");
    Report("repeat identify longest main-thread stall", repeatStall, "s");
    Report("repeat identify games changed", static_cast<double>(repeat.result.gamesChanged), "games");
    Report("repeat identify changed the dirty state", document.IsDirty() != dirtyBefore ? 1.0 : 0.0, "(0 = no)");
    ReportMemory("after repeat");
    return 0;
}

namespace
{

// A MAME-like XML DAT: machines with a description, ten or so ROMs and some other elements, about `megabytes` MB.
std::uint64_t WriteMameLikeXml(const std::filesystem::path& file, int megabytes)
{
    std::ofstream out(file, std::ios::binary);
    out << "<?xml version=\"1.0\"?>\n<!DOCTYPE datafile [\n<!ELEMENT datafile (header, machine*)>\n]>\n<datafile>\n  <header>\n    <name>Made-up MAME</name>\n  </header>\n";
    std::uint64_t machines = 0;
    std::uint64_t bytes = 0;
    const std::uint64_t target = static_cast<std::uint64_t>(megabytes) * 1024 * 1024;
    while (bytes < target)
    {
        std::string text = std::format("  <machine name=\"made{0}\" sourcefile=\"made.cpp\" cloneof=\"made{1}\">\n    <description>Made-up Machine {0} (set {2})</description>\n    <year>1993</year>\n"
                                       "    <manufacturer>Made Up Works</manufacturer>\n",
                                       machines, machines / 3, machines % 7);
        for (int rom = 0; rom < 10; ++rom)
        {
            const Hashes hashes = HashesOf(machines * 16 + static_cast<std::uint64_t>(rom));
            text += std::format("    <rom name=\"made{0}.{1}\" size=\"{2}\" crc=\"{3}\" sha1=\"{4}\" region=\"maincpu\" offset=\"{5:x}\"/>\n", machines, rom, 4096 << (rom % 4), hashes.crc, hashes.sha1,
                                rom * 0x10000);
        }
        text += "    <chip type=\"cpu\" tag=\"maincpu\" name=\"Made-up CPU\" clock=\"8000000\"/>\n    <display tag=\"screen\" type=\"raster\" rotate=\"0\" width=\"320\" height=\"224\" refresh=\"60.000000\"/>\n"
                "    <input players=\"2\" coins=\"2\"><control type=\"joy\" buttons=\"3\" ways=\"8\"/></input>\n    <driver status=\"good\" emulation=\"good\" savestate=\"supported\"/>\n  </machine>\n";
        out << text;
        bytes += text.size();
        ++machines;
    }
    out << "</datafile>\n";
    return machines;
}

struct CountingSink : DatEntrySink
{
    std::uint64_t entries = 0;
    std::uint64_t roms = 0;
    void OnEntry(const DatEntry& entry) override
    {
        ++entries;
        roms += entry.roms.size();
    }
};

} // namespace

int DatXmlPhase(int megabytes, bool dom)
{
    TestFolder folder("DatXmlPerf");
    const std::filesystem::path file = folder.Path() / "mame.xml";
    PerfTimer generate;
    const std::uint64_t machines = WriteMameLikeXml(file, megabytes);
    Report("generate", generate.Seconds(), "s");
    Report("file size", static_cast<double>(std::filesystem::file_size(file)) / Megabyte, "MB");
    Report("machines", static_cast<double>(machines), "machines");
    ReportMemory("before reading");
    PerfTimer timer;
    if (dom)
    {
        std::expected<XmlDocument, Error> document = XmlDocument::LoadFile(file);
        if (!document)
        {
            std::fprintf(stderr, "error: %s\n", document.error().ToString().c_str());
            return 1;
        }
        Report("XmlDocument::LoadFile", timer.Seconds(), "s");
        ReportMemory("with the document loaded");
        std::uint64_t entries = 0;
        for (const XmlNode& child : document->DocumentElement().Children("machine"))
        {
            (void)child;
            ++entries;
        }
        Report("machines found", static_cast<double>(entries), "machines");
    }
    else
    {
        CountingSink sink;
        const DatReadResult result = DatFileReader::Read(file, sink);
        Report("DatFileReader::Read", timer.Seconds(), "s");
        Report("machines found", static_cast<double>(sink.entries), "machines");
        Report("roms found", static_cast<double>(sink.roms), "roms");
        Report("damaged entries", static_cast<double>(result.malformed), "entries");
    }
    ReportMemory("after reading");
    return 0;
}

} // namespace RetroManagerPerf
