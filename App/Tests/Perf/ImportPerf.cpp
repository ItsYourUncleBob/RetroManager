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

void ReportMemory(const char* when)
{
    Report(std::string("peak working set ") + when, static_cast<double>(PerfProcess::PeakWorkingSetBytes()) / (1024.0 * 1024.0), "MB");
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

// A gamelist.xml with games of one system, every game with a description, metadata, an image and a video.
void WriteSystem(const std::filesystem::path& root, const std::string& system, int games)
{
    const std::filesystem::path folder = root / "roms" / system;
    std::filesystem::create_directories(folder / "media" / "images");
    std::string xml = "<?xml version=\"1.0\"?>\n<gameList>\n";
    for (int i = 0; i < games; ++i)
    {
        xml += std::format("  <game id=\"{0}\"><path>./Game {0}.sfc</path><name>Made-up Game {0}</name><desc>Invented text for game {0}, about as long as a short real description would be.</desc>"
                           "<rating>0.5</rating><releasedate>19930101T000000</releasedate><developer>Made Up Works</developer><publisher>Invented Games</publisher><genre>Adventure</genre>"
                           "<image>./media/images/Game {0}.png</image><video>./media/videos/Game {0}.mp4</video></game>\n",
                           i + 1);
        std::ofstream(folder / "media" / "images" / std::format("Game {}.png", i + 1)).put('x');
    }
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

// Runs one import through the runner on this thread's queue; returns the longest single Drain (the main-thread stall).
double RunImport(GDWorkerPool& pool, GDMainThreadQueue& queue, GDDocument& document, GDCommandStack& stack, const RetroSystemTable& table, ImportResult& result,
                 double& wallSeconds)
{
    ImportRequest request;
    request.kind = ImportCommandKind::ImportData;
    ImportRunner runner(pool, queue, document, stack, request, table);
    Finished finished;
    runner.Finished.Connect(&finished, &Finished::OnFinished);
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

int ImportPhase(int games, int systems)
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
        const std::string id = table->Systems()[static_cast<std::size_t>(s) % table->Systems().size()].id;
        WriteSystem(share, id, perSystem);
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
    const double firstStall = RunImport(pool, queue, document, stack, *table, first, wall);
    Report("first import wall", wall, "s");
    Report("first import read", first.readSeconds, "s");
    Report("first import plan", first.planSeconds, "s");
    Report("first import apply", first.applySeconds, "s");
    Report("first import longest main-thread stall", firstStall, "s");
    Report("first import created", static_cast<double>(first.applied.created), "games");
    Report("first import problems", static_cast<double>(first.problems.size()), "problems");
    ReportMemory("after first import");

    PerfTimer saveTimer;
    const std::expected<void, Error> saved = GDSerializer(GDDescription::Instance()).Save(document);
    Report("save after import", saveTimer.Seconds(), "s");
    if (!saved)
        std::fprintf(stderr, "save failed: %s\n", saved.error().ToString().c_str());
    stack.MarkSaved(document);

    ImportResult repeat;
    const double repeatStall = RunImport(pool, queue, document, stack, *table, repeat, wall);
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
    PerfTimer redo;
    stack.Redo();
    Report("redo", redo.Seconds(), "s");
    ReportMemory("at the end");
    return 0;
}

} // namespace RetroManagerPerf
