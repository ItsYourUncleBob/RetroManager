#include "Perf/ImportPerf.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <vector>

#include "Data/Games/GamesConfig.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroFolderSource.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "GDCommandStack.h"
#include "GDDescription.h"
#include "GDDocument.h"
#include "GDMainThreadQueue.h"
#include "GDRegistry.h"
#include "Import/ImportProgress.h"
#include "GDSerializer.h"
#include "GDWorkerPool.h"
#include "Import/ImportRunner.h"
#include "Perf/PerfProcess.h"
#include "Perf/PerfTimer.h"
#include "Support/TestFolder.h"
#include "Support/TestNewProject.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManagerPerf
{

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

void Report(const std::string& name, double value, const char* unit)
{
    std::printf("%s: %.3f %s\n", name.c_str(), value, unit);
}

constexpr double Megabyte = 1024.0 * 1024.0;

// Memory at one point of the run: working set, private bytes, peak working set and (when `heap`) the bytes in use in the process heaps.
// The difference between private bytes and live heap bytes is memory the allocator holds but has not handed out.
void ReportMemory(const char* when, bool heap = true)
{
    std::string line = std::format("memory {}: working set {:.0f} MB, private {:.0f} MB, peak working set {:.0f} MB", when,
                                   static_cast<double>(PerfProcess::WorkingSetBytes()) / Megabyte, static_cast<double>(PerfProcess::PrivateBytes()) / Megabyte,
                                   static_cast<double>(PerfProcess::PeakWorkingSetBytes()) / Megabyte);
    if (heap)
        line += std::format(", heap in use {:.0f} MB", static_cast<double>(PerfProcess::HeapLiveBytes()) / Megabyte);
    std::printf("%s\n", line.c_str());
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

// A gamelist.xml with games of one system, every game with a description, metadata, an image and a video, and the ROM file of every game
// (with an extension of the system, so that the folder scan accepts it). A tenth more ROM files than the list names are there as well: the
// import scans the folder beside the list and adds those.
void WriteSystem(const std::filesystem::path& root, const std::string& system, const std::string& extension, int games)
{
    const std::filesystem::path folder = root / "roms" / system;
    std::filesystem::create_directories(folder / "media" / "images");
    std::string xml = "<?xml version=\"1.0\"?>\n<gameList>\n";
    for (int i = 0; i < games; ++i)
    {
        xml += std::format("  <game id=\"{0}\"><path>./Game {0}{1}</path><name>Made-up Game {0}</name><desc>Invented text for game {0}, about as long as a short real description would be.</desc>"
                           "<rating>0.5</rating><releasedate>19930101T000000</releasedate><developer>Made Up Works</developer><publisher>Invented Games</publisher><genre>Adventure</genre>"
                           "<image>./media/images/Game {0}.png</image><video>./media/videos/Game {0}.mp4</video></game>\n",
                           i + 1, extension);
        std::ofstream(folder / "media" / "images" / std::format("Game {}.png", i + 1)).put('x');
        std::ofstream(folder / std::format("Game {}{}", i + 1, extension)).put('x');
    }
    for (int i = 0; i < games / 10; ++i)
        std::ofstream(folder / std::format("Unlisted {}{}", i + 1, extension)).put('x');
    xml += "</gameList>\n";
    std::ofstream(folder / "gamelist.xml", std::ios::binary) << xml;
}

struct Finished : SignalReceiver
{
    bool done = false;
    ImportResult result;
    void OnFinished(const ImportResult& value)
    {
        done = true;
        result = value;
    }
};

// Reports the memory when the runner moves to a new phase (the first Planning progress means the reading is done, the first Applying
// progress means the plan is made) and when it has finished (the applier, and with it the plan, is gone; the runner and its read data are not).
// `heap` also walks the heaps at each point, which takes time that belongs to no phase: use it for the memory, not for the times.
struct PhaseMemory : SignalReceiver
{
    bool heap = false;
    ImportProgress::Phase last = ImportProgress::Phase::Reading;
    const char* prefix = "";

    void OnProgress(const ImportProgress& progress)
    {
        if (progress.phase == last)
            return;
        last = progress.phase;
        if (progress.phase == ImportProgress::Phase::Planning)
            ReportMemory((std::string(prefix) + " after read").c_str(), heap);
        else if (progress.phase == ImportProgress::Phase::Applying)
            ReportMemory((std::string(prefix) + " after plan").c_str(), heap);
        else if (progress.phase == ImportProgress::Phase::Done)
            ReportMemory((std::string(prefix) + " after apply, runner alive").c_str(), heap);
    }
};

// Runs one import through the runner on this thread's queue; returns the longest single Drain (the main-thread stall). Leaves the runner
// destroyed on return; `memoryLabel` names the memory lines (empty: none).
double RunImport(GDWorkerPool& pool, GDMainThreadQueue& queue, GDDocument& document, GDCommandStack& stack, const RetroSystemTable& table, ImportResult& result,
                 double& wallSeconds, const char* memoryLabel, bool heapInRun)
{
    ImportRequest request;
    request.kind = ImportCommandKind::ImportData;
    ImportRunner runner(pool, queue, document, stack, request, table);
    Finished finished;
    runner.Finished.Connect(&finished, &Finished::OnFinished);
    PhaseMemory memory;
    memory.heap = heapInRun;
    memory.prefix = memoryLabel;
    if (memoryLabel[0] != '\0')
        runner.ProgressChanged.Connect(&memory, &PhaseMemory::OnProgress);
    PerfTimer wall;
    runner.Start();
    double longest = 0.0;
    while (!finished.done)
    {
        PerfTimer drain;
        const std::size_t ran = queue.Drain();
        const double seconds = drain.Seconds();
        if (ran != 0)
            longest = std::max(longest, seconds);
        else
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    wallSeconds = wall.Seconds();
    result = finished.result;
    return longest;
}

} // namespace

int ImportPhase(int games, int systems, bool heapInRun)
{
    const std::filesystem::path assets(RETRO_ASSETS_DIR);
    const std::expected<RetroSystemTable, Error> table = RetroSystemTable::Load(assets / "Data" / "Systems.json");
    if (!table)
    {
        std::fprintf(stderr, "the system table did not load: %s\n", table.error().ToString().c_str());
        return 1;
    }
    TestFolder folder("ImportPerf");
    const std::filesystem::path share = folder.Path() / "files" / "share";
    PerfTimer generate;
    GDDocument document("ImportPerf");
    document.SetPath(folder.Path() / "Perf.rmproj");
    if (!document.SetRoot(TestNewProject::Create(document)))
        return 1;
    GDItem* systemsItem = FindChild<RetroSystems>(*FindChild<GamesData>(*document.Root()));
    GDItem* config = FindChild<GamesConfig>(*FindChild<GamesData>(*document.Root()));
    const int perSystem = games / systems;
    for (int s = 0; s < systems; ++s)
    {
        const RetroSystemInfo& info = table->Systems()[static_cast<std::size_t>(s) % table->Systems().size()];
        const std::string& id = info.id;
        WriteSystem(share, id, info.extensions.empty() ? std::string(".sfc") : info.extensions.front(), perSystem);
        auto system = GDRegistry::Instance().Create<RetroSystem>(CreateMode::New);
        system->SetName(id);
        system->SetSystem(id);
        system->SetIsIncluded(true);
        (void)systemsItem->AddChild(std::move(system));
    }
    auto source = GDRegistry::Instance().Create<RetroFolderSource>(CreateMode::New);
    source->SetName("Generated");
    source->SetFolderPath("files/share");
    source->SetUseForRoms(true);
    source->SetUseForMetaData(true);
    (void)config->AddChild(std::move(source));
    Report("generate files", generate.Seconds(), "s");
    Report("games", static_cast<double>(perSystem) * systems, "games");
    ReportMemory("before import");

    GDMainThreadQueue queue;
    GDWorkerPool pool(queue);
    GDCommandStack stack;
    ImportResult first;
    double wall = 0.0;
    const double firstStall = RunImport(pool, queue, document, stack, *table, first, wall, "first import", heapInRun);
    Report("first import wall", wall, "s");
    Report("first import read", first.readSeconds, "s");
    Report("first import plan", first.planSeconds, "s");
    Report("first import apply", first.applySeconds, "s");
    Report("first import longest main-thread stall", firstStall, "s");
    Report("first import created", static_cast<double>(first.applied.created), "games");
    Report("first import problems", static_cast<double>(first.problems.size()), "problems");
    ReportMemory("after first import, runner destroyed");

    PerfTimer saveTimer;
    const std::expected<void, Error> saved = GDSerializer(GDDescription::Instance()).Save(document);
    Report("save after import", saveTimer.Seconds(), "s");
    if (!saved)
        std::fprintf(stderr, "save failed: %s\n", saved.error().ToString().c_str());
    stack.MarkSaved(document);
    ReportMemory("after save");

    ImportResult repeat;
    const double repeatStall = RunImport(pool, queue, document, stack, *table, repeat, wall, "", false);
    Report("repeat import wall", wall, "s");
    Report("repeat import read", repeat.readSeconds, "s");
    Report("repeat import plan", repeat.planSeconds, "s");
    Report("repeat import apply", repeat.applySeconds, "s");
    Report("repeat import longest main-thread stall", repeatStall, "s");
    Report("repeat import changes", static_cast<double>(repeat.applied.created + repeat.applied.updated + repeat.applied.excluded), "items");
    Report("repeat import dirty", document.IsDirty() ? 1.0 : 0.0, "(0 = not dirty)");

    PerfTimer undo;
    stack.Undo();
    Report("undo", undo.Seconds(), "s");
    ReportMemory("after undo");
    PerfTimer redo;
    stack.Redo();
    Report("redo", redo.Seconds(), "s");
    ReportMemory("after redo");
    PerfTimer undoAgain;
    stack.Undo();
    Report("undo again", undoAgain.Seconds(), "s");
    stack.Redo();
    PerfTimer clear;
    stack.Clear();
    Report("clear the command stack", clear.Seconds(), "s");
    ReportMemory("after clearing the command stack");
    return 0;
}

} // namespace RetroManagerPerf
