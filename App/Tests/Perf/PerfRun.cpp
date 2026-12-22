#include "Perf/PerfRun.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroTreeColumns.h"
#include "FileUtil.h"
#include "GDCommandStack.h"
#include "GDDescription.h"
#include "GDDocument.h"
#include "GDFixupTable.h"
#include "GDObjectIndex.h"
#include "GDReferenceIndex.h"
#include "GDLoader.h"
#include "GDProjectSaver.h"
#include "GDSerializer.h"
#include "GDSetPropertyCommand.h"
#include "JsonParser.h"
#include "Perf/PerfProcess.h"
#include "Perf/PerfReport.h"
#include "Perf/PerfTimer.h"
#include "Support/LargeProjectBuilder.h"
#include "Systems/RetroSystemTable.h"
#include "Value.h"

namespace RetroManagerPerf
{

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

namespace fs = std::filesystem;

constexpr double MegaBytes = 1024.0 * 1024.0;

// The files of the project folder with their sizes.
struct FolderStats
{
    std::size_t files = 0;
    std::uint64_t bytes = 0;
    std::uint64_t largestBytes = 0;
    std::string largestName;
};

FolderStats Measure(const fs::path& folder)
{
    FolderStats stats;
    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder))
    {
        if (!entry.is_regular_file())
            continue;
        const std::uint64_t size = entry.file_size();
        ++stats.files;
        stats.bytes += size;
        if (size > stats.largestBytes)
        {
            stats.largestBytes = size;
            stats.largestName = fs::relative(entry.path(), folder).generic_string();
        }
    }
    return stats;
}

std::map<std::string, fs::file_time_type> ModificationTimes(const fs::path& folder)
{
    std::map<std::string, fs::file_time_type> times;
    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder))
    {
        if (entry.is_regular_file())
            times[entry.path().generic_string()] = entry.last_write_time();
    }
    return times;
}

void ReportStats(const char* prefix, const FolderStats& stats)
{
    PerfReport::Line(std::format("{}files", prefix), static_cast<long long>(stats.files), "files");
    PerfReport::Line(std::format("{}bytes", prefix), static_cast<long long>(stats.bytes), "bytes");
    PerfReport::Line(std::format("{}largest_file", prefix), std::format("{} ({} bytes)", stats.largestName, stats.largestBytes));
}

std::expected<RetroSystemTable, std::string> LoadTable(const PerfOptions& options)
{
    const fs::path file = options.assets / "Data" / "Systems.json";
    std::expected<RetroSystemTable, Error> table = RetroSystemTable::Load(file);
    if (!table)
        return std::unexpected("cannot read the system table: " + table.error().ToString());
    return std::move(*table);
}

// The files of the project folder in path order.
std::vector<fs::path> ProjectFiles(const fs::path& folder)
{
    std::vector<fs::path> files;
    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder))
    {
        if (entry.is_regular_file())
            files.push_back(entry.path());
    }
    std::ranges::sort(files);
    return files;
}

// Reads and parses a share of the files on each of several threads (as the loader does).
class ParallelParse
{
public:
    ParallelParse(const std::vector<fs::path>& files, std::vector<JsonValue>& results) : m_files(files), m_results(results) {}

    void Run()
    {
        for (std::size_t i = m_next.fetch_add(1); i < m_files.size(); i = m_next.fetch_add(1))
        {
            const std::expected<std::string, Error> text = FileUtil::ReadTextFile(m_files[i]);
            if (!text)
                continue;
            std::expected<JsonValue, Error> parsed = JsonParser::Parse(*text, m_files[i]);
            if (parsed)
                m_results[i] = std::move(*parsed);
        }
    }

private:
    const std::vector<fs::path>& m_files;
    std::vector<JsonValue>& m_results;
    std::atomic<std::size_t> m_next{0};
};

// Where the time of a load goes, from the loader's own public pieces (so an approximation of what LoadProject does inside): reading and
// parsing the files on one thread and on several, creating the objects from the parsed records (one file after the other, as LoadProject
// does), and resolving the references that point into another file.
void ReportLoadBreakdown(const fs::path& folder)
{
    const std::vector<fs::path> files = ProjectFiles(folder);

    double readSeconds = 0;
    double parseSeconds = 0;
    for (const fs::path& file : files)
    {
        PerfTimer timer;
        const std::expected<std::string, Error> text = FileUtil::ReadTextFile(file);
        readSeconds += timer.Seconds();
        if (!text)
            continue;
        timer.Restart();
        const std::expected<JsonValue, Error> parsed = JsonParser::Parse(*text, file);
        parseSeconds += timer.Seconds();
    }
    PerfReport::Line("breakdown_read_files_one_thread", readSeconds, "s");
    PerfReport::Line("breakdown_parse_json_one_thread", parseSeconds, "s");

    std::vector<JsonValue> parsed(files.size());
    PerfTimer timer;
    {
        ParallelParse work(files, parsed);
        const std::size_t threadCount = std::min<std::size_t>({std::max<std::size_t>(1, std::thread::hardware_concurrency()), 16, files.size()});
        std::vector<std::jthread> threads;
        for (std::size_t i = 0; i < threadCount; ++i)
            threads.emplace_back(&ParallelParse::Run, &work);
    }
    PerfReport::Line("breakdown_read_and_parse_threads", timer.Seconds(), "s");

    GDLoader loader(GDDescription::Instance());
    GDObjectIndex index;
    GDFixupTable fixups;
    GDReferenceIndex references;
    std::vector<std::unique_ptr<GDObject>> created;
    timer.Restart();
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        const JsonValue* record = parsed[i].Find("$root");
        if (record == nullptr)
            continue;
        std::expected<std::unique_ptr<GDObject>, Error> object = loader.LoadRecord(*record, nullptr, index, fixups, references, files[i]);
        if (object)
            created.push_back(std::move(*object));
    }
    PerfReport::Line("breakdown_create_objects", timer.Seconds(), "s");
    PerfReport::Line("breakdown_references_waiting_for_other_files", static_cast<long long>(fixups.Count()), "references");

    timer.Restart();
    std::size_t resolved = 0;
    for (const std::unique_ptr<GDObject>& root : created)
    {
        for (GDObject* object : root->Subtree())
            resolved += fixups.ResolveFor(*object, references);
    }
    PerfReport::Line("breakdown_resolve_cross_file_references", timer.Seconds(), "s");
    PerfReport::Line("breakdown_references_resolved", static_cast<long long>(resolved), "references");
}

} // namespace

std::expected<void, std::string> PerfRun::RunAll(const PerfOptions& options)
{
    const std::expected<RetroSystemTable, std::string> table = LoadTable(options);
    if (!table)
        return std::unexpected(table.error());

    PerfReport::Line("cpu", PerfProcess::CpuName());
    PerfReport::Line("systems", static_cast<long long>(options.systems), "systems");

    LargeProjectSize size;
    size.systems = options.systems;
    size.gamesPerSystem = options.games;
    size.mediaPerGame = options.media;
    size.scrapedGamesPerSystem = options.scrapedGames;

    PerfTimer timer;
    std::expected<LargeProject, Error> built = LargeProjectBuilder::Build(size, *table);
    if (!built)
        return std::unexpected("build failed: " + built.error().ToString());
    PerfReport::Line("build_time", timer.Seconds(), "s");
    PerfReport::Line("games", static_cast<long long>(built->gameCount), "objects");
    PerfReport::Line("scraper_games", static_cast<long long>(built->scraperGameCount), "objects");
    PerfReport::Line("media_records", static_cast<long long>(built->mediaCount), "objects");

    const fs::path folder = fs::temp_directory_path() / std::format("RetroManagerPerf_{}", std::chrono::steady_clock::now().time_since_epoch().count());
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder);
    built->document->SetPath(folder / "Large.rmproj");

    const GDSerializer serializer(GDDescription::Instance());
    timer.Restart();
    std::expected<GDSavePlan, Error> plan = GDProjectSaver::Plan(serializer, *built->document);
    if (!plan)
        return std::unexpected("save plan failed: " + plan.error().ToString());
    const double planSeconds = timer.Seconds();
    timer.Restart();
    const GDSaveResult result = GDProjectSaver::Execute(*built->document, *plan);
    const double executeSeconds = timer.Seconds();
    if (!result.Succeeded())
        return std::unexpected("save failed: " + result.ProblemText());
    PerfReport::Line("save_full_plan_time", planSeconds, "s");
    PerfReport::Line("save_full_write_time", executeSeconds, "s");
    PerfReport::Line("save_full_time", planSeconds + executeSeconds, "s");
    PerfReport::Line("save_full_files_written", static_cast<long long>(result.Count(GDFileOutcome::Done)), "files");
    ReportStats("disk_", Measure(folder));
    PerfReport::Line("peak_memory_build_and_save", static_cast<double>(PerfProcess::PeakWorkingSetBytes()) / MegaBytes, "MB", 1);

    // Free the generated project, then measure the load in a process of its own.
    built.value().document.reset();
    std::vector<std::string> arguments{"--phase-load", folder.generic_string(), "--assets", options.assets.generic_string()};
    if (options.breakdown)
        arguments.emplace_back("--breakdown");
    const int code = PerfProcess::RunSelf(arguments);

    if (!options.keep)
        fs::remove_all(folder, ec);
    else
        PerfReport::Line("kept_folder", folder.generic_string());
    if (code != 0)
        return std::unexpected(std::format("the load phase failed (exit code {})", code));
    return {};
}

// What painting a tree row costs: one GDItem::TreeCell call of the "games" column on GamesData (the total over every game, cached) and on
// the first RetroSystem (counts its own games), cold (the first call after the load) and warm (the next), and the call after a game's
// IsIncluded was changed through the command layer (the cache is rebuilt).
void PerfRun::ReportTreeCells(GDDocument& document)
{
    GamesData* games = nullptr;
    RetroSystem* system = nullptr;
    for (GDObject* object : document.Root()->Subtree())
    {
        if (games == nullptr)
            games = dynamic_cast<GamesData*>(object);
        if (system == nullptr)
            system = dynamic_cast<RetroSystem*>(object);
        if (games != nullptr && system != nullptr)
            break;
    }
    if (games == nullptr || system == nullptr || system->Children().empty())
        return;
    PerfReport::Line("tree_cell_system_games", static_cast<long long>(system->Children().size()), "games");
    const auto measure = [&](const char* name, const GDItem& item)
    {
        PerfTimer timer;
        const GDTreeCell cell = item.TreeCell(RetroTreeColumns::Games);
        PerfReport::Line(name, timer.Seconds() * 1.0e6, "us", 1);
        return cell.text;
    };
    const std::string total = measure("tree_cell_games_cold", *games);
    measure("tree_cell_games_warm", *games);
    measure("tree_cell_system_cold", *system);
    measure("tree_cell_system_warm", *system);
    PerfReport::Line("tree_cell_games_total", total);

    GDCommandStack stack;
    const auto* firstGame = static_cast<RetroGame*>(system->Children().front().get());
    std::expected<std::unique_ptr<GDSetPropertyCommand>, Error> command =
        GDSetPropertyCommand::Create(*system->Children().front(), "IsIncluded", Value::From(!firstGame->IsIncluded()));
    if (command)
    {
        stack.Execute(std::move(*command));
        measure("tree_cell_games_after_change", *games);
        measure("tree_cell_games_warm_again", *games);
        stack.Undo();
    }
}

std::expected<void, std::string> PerfRun::RunLoadAndChange(const PerfOptions& options)
{
    const fs::path folder = options.folder;
    GDDocument document("Loaded");
    GDLoader loader(GDDescription::Instance());

    PerfTimer timer;
    const std::expected<void, Error> loaded = loader.LoadProject(document, folder);
    const double loadSeconds = timer.Seconds();
    if (!loaded)
        return std::unexpected("load failed: " + loaded.error().ToString());
    if (!loader.Problems().empty())
        return std::unexpected(std::format("the load reported {} problem files", loader.Problems().size()));
    PerfReport::Line("load_time", loadSeconds, "s");
    PerfReport::Line("load_objects", static_cast<long long>(document.Objects().Count()), "objects");
    PerfReport::Line("peak_memory_load", static_cast<double>(PerfProcess::PeakWorkingSetBytes()) / MegaBytes, "MB", 1);
    PerfReport::Line("memory_after_load", static_cast<double>(PerfProcess::WorkingSetBytes()) / MegaBytes, "MB", 1);

    ReportTreeCells(document);

    // Find the first game of the first system.
    RetroGame* game = nullptr;
    for (GDObject* object : document.Root()->Subtree())
    {
        game = dynamic_cast<RetroGame*>(object);
        if (game != nullptr)
            break;
    }
    if (game == nullptr)
        return std::unexpected("the loaded project has no game");
    const std::string original = game->Description();

    GDCommandStack stack;
    stack.MarkSaved(document);
    const GDSerializer serializer(GDDescription::Instance());

    // Nothing changed: what does a save cost?
    timer.Restart();
    std::expected<GDSavePlan, Error> unchangedPlan = GDProjectSaver::Plan(serializer, document);
    if (!unchangedPlan)
        return std::unexpected("save plan failed: " + unchangedPlan.error().ToString());
    PerfReport::Line("save_unchanged_plan_time", timer.Seconds(), "s");
    PerfReport::Line("save_unchanged_files_to_write", static_cast<long long>(unchangedPlan->FilesToWrite().size()), "files");

    // Change one property of one game through the command layer.
    std::expected<std::unique_ptr<GDSetPropertyCommand>, Error> command =
        GDSetPropertyCommand::Create(*game, "Description", Value::From(std::string("A changed description made by the measurement program.")));
    if (!command)
        return std::unexpected("cannot change the game: " + command.error().ToString());
    timer.Restart();
    stack.Execute(std::move(*command));
    PerfReport::Line("change_time", timer.Seconds(), "s");

    const std::map<std::string, fs::file_time_type> before = ModificationTimes(folder);
    // Make sure a rewrite shows in the modification time.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    timer.Restart();
    std::expected<GDSavePlan, Error> plan = GDProjectSaver::Plan(serializer, document);
    if (!plan)
        return std::unexpected("save plan failed: " + plan.error().ToString());
    const double planSeconds = timer.Seconds();
    timer.Restart();
    const GDSaveResult result = GDProjectSaver::Execute(document, *plan);
    const double executeSeconds = timer.Seconds();
    if (!result.Succeeded())
        return std::unexpected("save failed: " + result.ProblemText());
    stack.MarkSaved(document);
    PerfReport::Line("save_one_change_plan_time", planSeconds, "s");
    PerfReport::Line("save_one_change_write_time", executeSeconds, "s");
    PerfReport::Line("save_one_change_time", planSeconds + executeSeconds, "s");
    PerfReport::Line("save_one_change_files_rewritten", static_cast<long long>(result.Count(GDFileOutcome::Done)), "files");
    PerfReport::Line("save_one_change_files_total", static_cast<long long>(before.size()), "files");
    const std::map<std::string, fs::file_time_type> after = ModificationTimes(folder);
    long long changedOnDisk = 0;
    for (const auto& [path, time] : after)
    {
        const auto found = before.find(path);
        if (found == before.end() || found->second != time)
            ++changedOnDisk;
    }
    PerfReport::Line("save_one_change_files_changed_on_disk", changedOnDisk, "files");

    // Undo the change.
    timer.Restart();
    stack.Undo();
    PerfReport::Line("undo_time", timer.Seconds(), "s");
    PerfReport::Line("undo_restored_value", game->Description() == original ? "yes" : "no");
    std::expected<GDSavePlan, Error> undonePlan = GDProjectSaver::Plan(serializer, document);
    if (!undonePlan)
        return std::unexpected("save plan failed: " + undonePlan.error().ToString());
    PerfReport::Line("undo_files_to_write", static_cast<long long>(undonePlan->FilesToWrite().size()), "files");

    PerfReport::Line("peak_memory_total", static_cast<double>(PerfProcess::PeakWorkingSetBytes()) / MegaBytes, "MB", 1);
    if (options.breakdown)
    {
        // What it costs to register the whole tree in the document's indexes and to index every reference (LoadProject does this once).
        std::unique_ptr<GDProject> root = document.ReleaseRoot();
        timer.Restart();
        const std::expected<void, Error> attached = document.SetRoot(std::move(root));
        if (!attached)
            return std::unexpected("cannot attach the tree again: " + attached.error().ToString());
        PerfReport::Line("breakdown_register_objects_and_index_references", timer.Seconds(), "s");
        timer.Restart();
        document.MarkSaved();
        PerfReport::Line("breakdown_mark_saved", timer.Seconds(), "s");
        ReportLoadBreakdown(folder);
    }
    return {};
}

} // namespace RetroManagerPerf
