// RetroManagerSourcesPerf: measures the game list reader, ROM hashing and the ROM index with generated data (Docs/Design/Sources.md).
// Not part of the normal test run. Each phase is meant to run in its own process so that the peak memory belongs to it:
//   RetroManagerSourcesPerf --phase gamelist [--games N]      read a generated gamelist.xml of N games (default 20000)
//   RetroManagerSourcesPerf --phase throughput [--mb N]       hash N MB of generated files on the pool (default 384)
//   RetroManagerSourcesPerf --phase batch [--files N]         scan and hash N small generated files, cold and with a warm index (default 5000)
//   RetroManagerSourcesPerf --phase import [--games N] [--systems N] [--heap-in-run 1]  Import Data of N generated games in N systems (default 50000 in 25), repeat, undo, save;
//                                                  memory after each phase (--heap-in-run walks the heaps inside the first import too: that run's times are not valid)
//   RetroManagerSourcesPerf --phase identify [--games N] [--systems N] [--files N] [--entries N]  Identify Games of N generated games (default 50000 in 25) against N generated DAT files
//                                                  (default 300 files, 1,000,000 entries in all); times, longest main-thread stall, memory, undo, repeat
//   RetroManagerSourcesPerf --phase bulk [--games N] [--systems N]    every bulk curation command on N generated games (default 50000 in 25 systems): plan, apply (longest slice), undo, redo, repeat
//   RetroManagerSourcesPerf --phase filter [--games N] [--systems N] [--files LINES]  Filter By List File of N generated games (default 50000 in 25 systems, one system at a time) by a list of LINES lines each (default 500); plan time, longest main-thread stall, undo, repeat
//   RetroManagerSourcesPerf --phase dat-dom|dat-stream [--mb N]  read a generated MAME-style XML DAT of N MB (default 250) with the library's XmlDocument or the streaming reader
// Output: plain lines "name: value unit". Generated files live in a temporary folder that is removed again.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <vector>

#include "GDMainThreadQueue.h"
#include "GDWorkerPool.h"
#include "GameLists/GameListReader.h"
#include "Hashing/RomHashBatch.h"
#include "Hashing/RomHashRequests.h"
#include "Hashing/RomIndex.h"
#include "Import/RomScanner.h"
#include "Data/RetroDescriptionWidgets.h"
#include "Perf/BulkPerf.h"
#include "Perf/FilterPerf.h"
#include "Perf/IdentifyPerf.h"
#include "Perf/ImportPerf.h"
#include "Perf/PerfProcess.h"
#include "Perf/PerfTimer.h"
#include "Sources/ShareFolder.h"
#include "Support/TestBytes.h"
#include "Support/TestFolder.h"
#include "Support/TestMainThread.h"
#include "Support/TestZipWriter.h"

using namespace RetroManager;
using namespace RetroManagerPerf;
using namespace RetroManagerTests;

namespace
{

void Report(const char* name, double value, const char* unit)
{
    std::printf("%s: %.3f %s\n", name, value, unit);
}

void ReportMemory()
{
    Report("peak working set", static_cast<double>(PerfProcess::PeakWorkingSetBytes()) / (1024.0 * 1024.0), "MB");
}

int GameListPhase(int games)
{
    std::string xml = "<?xml version=\"1.0\"?>\n<gameList>\n";
    for (int i = 0; i < games; ++i)
    {
        xml += std::format("  <game id=\"{0}\"><path>./Game {0}.sfc</path><name>Made-up Game {0}</name><desc>Invented text for game {0}, about as long as a short real description would be. It goes on a little.</desc>"
                           "<rating>0.5</rating><releasedate>19930101T000000</releasedate><developer>Made Up Works</developer><publisher>Invented Games</publisher><genre>Adventure</genre><players>1-2</players>"
                           "<image>./media/images/Game {0}.png</image><thumbnail>./media/thumbnails/Game {0}.png</thumbnail><marquee>./media/marquees/Game {0}.png</marquee>"
                           "<video>./media/videos/Game {0}.mp4</video><favorite>{1}</favorite><playcount>{2}</playcount><crc32>0a1b2c3d</crc32><md5>0123456789abcdef0123456789abcdef</md5></game>\n",
                           i + 1, i % 2 == 0 ? "true" : "false", i % 7);
    }
    xml += "</gameList>\n";
    Report("gamelist size", static_cast<double>(xml.size()) / (1024.0 * 1024.0), "MB");
    ReportMemory();
    PerfTimer timer;
    const auto result = GameListReader::LoadText(xml, "Generated.xml");
    const double seconds = timer.Seconds();
    if (!result || result->list.games.size() != static_cast<std::size_t>(games))
    {
        std::fprintf(stderr, "error: the generated game list was not read completely\n");
        return 1;
    }
    Report("games", static_cast<double>(games), "games");
    Report("read gamelist", seconds, "s");
    Report("read gamelist rate", static_cast<double>(games) / seconds, "games/s");
    ReportMemory();
    return 0;
}

void WriteFile(const std::filesystem::path& path, const std::vector<std::byte>& bytes)
{
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

// Runs one batch to the end; returns the seconds.
double RunBatch(GenericData::GDWorkerPool& pool, GenericData::GDMainThreadQueue& queue, const std::shared_ptr<const FileSource>& source,
                std::vector<RomHashRequest> requests, RomHashBatch::Options options, std::size_t& hashed, std::size_t& fromIndex)
{
    PerfTimer timer;
    RomHashBatch batch(pool, source, std::move(requests), std::move(options));
    bool finished = false;
    struct Watcher : GenericData::SignalReceiver
    {
        bool* flag = nullptr;
        void OnFinished() { *flag = true; }
    } watcher;
    watcher.flag = &finished;
    batch.Finished.Connect(&watcher, &Watcher::OnFinished);
    batch.Start();
    TestMainThread::DrainUntil(queue, &finished, std::chrono::seconds(3600));
    hashed = 0;
    fromIndex = 0;
    for (const RomHashOutcome& outcome : batch.Outcomes())
    {
        hashed += outcome.status == RomHashOutcome::Status::Hashed ? 1 : 0;
        fromIndex += outcome.status == RomHashOutcome::Status::FromIndex ? 1 : 0;
    }
    return timer.Seconds();
}

int ThroughputPhase(int megabytes)
{
    TestFolder folder("SourcesPerfThroughput");
    constexpr int FileMb = 48;
    const int files = std::max(1, megabytes / FileMb);
    const std::vector<std::byte> block = TestBytes::Pattern(static_cast<std::size_t>(FileMb) * 1024 * 1024, 7);
    for (int i = 0; i < files; ++i)
        WriteFile(folder.Path() / "roms" / "snes" / std::format("Big {}.sfc", i), block);
    const double totalMb = static_cast<double>(files) * FileMb;
    auto share = ShareFolder::Open(folder.Path());
    if (!share)
        return 1;
    const std::shared_ptr<const FileSource> source = std::shared_ptr<FileSource>(std::move(*share));
    RetroSystemInfo system;
    system.id = "snes";
    system.extensions = {".sfc"};
    const auto scan = RomScanner::Scan(*source, system);
    if (!scan)
        return 1;

    for (const std::size_t threads : {std::size_t{1}, GenericData::GDWorkerPool::DefaultThreadCount()})
    {
        GenericData::GDMainThreadQueue queue;
        GenericData::GDWorkerPool pool(queue, threads);
        std::size_t hashed = 0;
        std::size_t fromIndex = 0;
        const double seconds = RunBatch(pool, queue, source, RomHashRequests::FromScan(*scan, system), {}, hashed, fromIndex);
        const std::string name = std::format("hash {} MB, {} thread(s)", totalMb, threads);
        Report((name + " time").c_str(), seconds, "s");
        Report((name + " throughput").c_str(), totalMb / seconds, "MB/s");
    }
    ReportMemory();
    return 0;
}

int BatchPhase(int count)
{
    TestFolder folder("SourcesPerfBatch");
    for (int i = 0; i < count; ++i)
    {
        const std::vector<std::byte> bytes = TestBytes::Pattern(2048 + static_cast<std::size_t>(i % 9) * 512, static_cast<std::uint32_t>(i + 1));
        if (i % 5 == 4)
            WriteFile(folder.Path() / "roms" / "snes" / std::format("Zipped {:05}.zip", i), TestZipWriter::SingleEntry(std::format("Inner {}.sfc", i), bytes, true));
        else
            WriteFile(folder.Path() / "roms" / "snes" / std::format("Game {:05}.sfc", i), bytes);
    }
    auto share = ShareFolder::Open(folder.Path());
    if (!share)
        return 1;
    const std::shared_ptr<const FileSource> source = std::shared_ptr<FileSource>(std::move(*share));
    RetroSystemInfo system;
    system.id = "snes";
    system.extensions = {".sfc", ".zip"};

    PerfTimer scanTimer;
    const auto scan = RomScanner::Scan(*source, system);
    Report("scan", scanTimer.Seconds(), "s");
    if (!scan || scan->roms.size() != static_cast<std::size_t>(count))
        return 1;

    GenericData::GDMainThreadQueue queue;
    GenericData::GDWorkerPool pool(queue);
    const std::filesystem::path indexFile = folder.Path() / "Project" / "RomIndex.json";
    RomIndex index;
    RomHashBatch::Options options;
    options.index = &index;
    options.indexFile = indexFile;
    std::size_t hashed = 0;
    std::size_t fromIndex = 0;

    double seconds = RunBatch(pool, queue, source, RomHashRequests::FromScan(*scan, system), options, hashed, fromIndex);
    Report("batch without index (cold), files", static_cast<double>(hashed), "files");
    Report("batch without index (cold)", seconds, "s");
    Report("index file size", static_cast<double>(std::filesystem::file_size(indexFile)) / 1024.0, "KB");

    PerfTimer loadTimer;
    std::string warning;
    RomIndex loaded = RomIndex::LoadOrEmpty(indexFile, warning);
    Report("load index", loadTimer.Seconds(), "s");
    options.index = &loaded;
    seconds = RunBatch(pool, queue, source, RomHashRequests::FromScan(*scan, system), options, hashed, fromIndex);
    Report("batch with warm index, hashed", static_cast<double>(hashed), "files");
    Report("batch with warm index, from index", static_cast<double>(fromIndex), "files");
    Report("batch with warm index", seconds, "s");
    ReportMemory();
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    std::string phase;
    int games = 20000;
    int megabytes = 384;
    int files = 5000;
    int systems = 25;
    int entries = 1000000;
    bool heapInRun = false;
    for (int i = 1; i + 1 < argc; i += 2)
    {
        if (std::strcmp(argv[i], "--phase") == 0)
            phase = argv[i + 1];
        else if (std::strcmp(argv[i], "--games") == 0)
            games = std::atoi(argv[i + 1]);
        else if (std::strcmp(argv[i], "--mb") == 0)
            megabytes = std::atoi(argv[i + 1]);
        else if (std::strcmp(argv[i], "--files") == 0)
            files = std::atoi(argv[i + 1]);
        else if (std::strcmp(argv[i], "--systems") == 0)
            systems = std::atoi(argv[i + 1]);
        else if (std::strcmp(argv[i], "--entries") == 0)
            entries = std::atoi(argv[i + 1]);
        else if (std::strcmp(argv[i], "--heap-in-run") == 0)
            heapInRun = std::atoi(argv[i + 1]) != 0;
    }
    RetroDescriptionWidgets::Register();
    std::printf("cpu: %s\n", PerfProcess::CpuName().c_str());
    try
    {
        if (phase == "gamelist")
            return GameListPhase(games);
        if (phase == "throughput")
            return ThroughputPhase(megabytes);
        if (phase == "batch")
            return BatchPhase(files);
        if (phase == "import")
            return ImportPhase(games == 20000 ? 50000 : games, systems, heapInRun);
        if (phase == "identify")
            return IdentifyPhase(games == 20000 ? 50000 : games, systems, files == 5000 ? 300 : files, entries);
        if (phase == "filter")
            return FilterPhase(games == 20000 ? 50000 : games, systems, files == 5000 ? 500 : files);
        if (phase == "bulk")
            return BulkPhase(games == 20000 ? 50000 : games, systems);
        if (phase == "dat-dom" || phase == "dat-stream")
            return DatXmlPhase(megabytes == 384 ? 250 : megabytes, phase == "dat-dom");
    }
    catch (const std::exception& exception)
    {
        std::fprintf(stderr, "error: %s\n", exception.what());
        return 1;
    }
    std::fprintf(stderr, "usage: RetroManagerSourcesPerf --phase gamelist|throughput|batch|import|identify|filter|bulk|dat-dom|dat-stream [--games N] [--mb N] [--files N] [--systems N] [--heap-in-run 1] [--entries N]\n");
    return 2;
}
