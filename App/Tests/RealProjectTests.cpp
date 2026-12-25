// An optional test of a real collection. It runs only when the environment variable RETRO_REAL_PROJECT names a project folder, and then
// loads that project, runs Import Data in memory and prints what it found. Nothing is saved and nothing is written to any source: Import
// Data only reads (the ROM index is written by hashing alone, and this test never hashes). Without the variable it returns at once and
// prints nothing.
//
// A second test (RETRO_REAL_PROJECT and RETRO_REAL_TOPLISTS, the folder of the top-game lists) plans Filter By List File for snes and nes in memory:
// nothing is applied, saved or written; it prints counts only and checks the invariants of a plan. When the project's scrape cache folder holds LaunchBox
// data, the index is built (read only) and the plan is made again with it.

// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

#include "Curation/ListFileReader.h"
#include "Curation/ListFilterPlanner.h"
#include "Curation/ListFilterSnapshotBuilder.h"
#include "Curation/TopListLocator.h"
#include "Data/Games/GamesData.h"
#include "GameNames/LaunchBoxIndexBuilder.h"
#include "Data/Games/RetroFilesSource.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "GDCommandStack.h"
#include "GDDescription.h"
#include "GDDocument.h"
#include "GDLoader.h"
#include "Import/ImportRequest.h"
#include "Import/ImportService.h"
#include "Systems/RetroSystemTable.h"

using namespace GenericData;
using namespace RetroManager;

namespace
{

std::string EnvironmentValue(const char* name)
{
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, name) != 0 || value == nullptr)
        return {};
    std::string text(value);
    std::free(value);
    return text;
}

double PeakWorkingSetMegabytes()
{
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb = sizeof(counters);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
        return 0.0;
    return static_cast<double>(counters.PeakWorkingSetSize) / (1024.0 * 1024.0);
}

const RetroSystems* SystemsOf(const GDDocument& document)
{
    for (const auto& child : document.Root()->Children())
    {
        if (dynamic_cast<const GamesData*>(child.get()) == nullptr)
            continue;
        for (const auto& item : child->Children())
        {
            if (const auto* systems = dynamic_cast<const RetroSystems*>(item.get()))
                return systems;
        }
    }
    return nullptr;
}

std::map<std::string, std::size_t> GamesPerSystem(const GDDocument& document)
{
    std::map<std::string, std::size_t> counts;
    if (const RetroSystems* systems = SystemsOf(document))
    {
        for (const auto& system : systems->Children())
            counts[system->Name()] = system->Children().size();
    }
    return counts;
}

} // namespace

TEST_CASE("A real project can be imported in memory (only with RETRO_REAL_PROJECT)")
{
    const std::string folder = EnvironmentValue("RETRO_REAL_PROJECT");
    if (folder.empty())
        return;

    const auto started = std::chrono::steady_clock::now();
    const std::filesystem::path assets = RETRO_ASSETS_DIR;
    std::expected<RetroSystemTable, Error> table = RetroSystemTable::Load(assets / "Data" / "Systems.json");
    REQUIRE_MESSAGE(table.has_value(), (table ? "" : table.error().ToString()));

    GDDocument document("RealProject");
    GDLoader loader(GDDescription::Instance());
    const std::expected<void, Error> loaded = loader.LoadProject(document, std::filesystem::path(folder));
    REQUIRE_MESSAGE(loaded.has_value(), (loaded ? "" : loaded.error().ToString()));
    GDCommandStack stack;

    const std::map<std::string, std::size_t> before = GamesPerSystem(document);
    ImportRequest request;
    request.kind = ImportCommandKind::ImportData;
    const std::expected<ImportResult, Error> imported = ImportService::Run(document, stack, request, *table);
    REQUIRE_MESSAGE(imported.has_value(), (imported ? "" : imported.error().ToString()));
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    const std::map<std::string, std::size_t> after = GamesPerSystem(document);

    std::printf("RETRO_REAL_PROJECT: games per system (before -> after)\n");
    std::set<std::string> names;
    for (const auto& [name, count] : before)
        names.insert(name);
    for (const auto& [name, count] : after)
        names.insert(name);
    std::size_t totalBefore = 0;
    std::size_t totalAfter = 0;
    for (const std::string& name : names)
    {
        const std::size_t b = before.contains(name) ? before.at(name) : 0;
        const std::size_t a = after.contains(name) ? after.at(name) : 0;
        totalBefore += b;
        totalAfter += a;
        std::printf("  %-14s %7zu -> %7zu\n", name.c_str(), b, a);
    }
    std::printf("  %-14s %7zu -> %7zu\n", "all systems", totalBefore, totalAfter);

    // Per source: how many games name it as the source of their ROM; and no two games of a system share a ROM path.
    std::map<std::string, std::size_t> perSource;
    std::size_t duplicates = 0;
    std::size_t withoutSource = 0;
    if (const RetroSystems* systems = SystemsOf(document))
    {
        for (const auto& systemItem : systems->Children())
        {
            std::set<std::string> paths;
            for (const auto& child : systemItem->Children())
            {
                const auto* game = dynamic_cast<const RetroGame*>(child.get());
                if (game == nullptr)
                    continue;
                const auto* source = dynamic_cast<const RetroFilesSource*>(document.Find(game->SourceForRomRef().id));
                if (source != nullptr)
                    ++perSource[source->Name()];
                else
                    ++withoutSource;
                if (!game->RomPath().empty() && !paths.insert(game->RomPath()).second)
                {
                    ++duplicates;
                    if (duplicates <= 5)
                        std::printf("  duplicate ROM path in %s: %s\n", systemItem->Name().c_str(), game->RomPath().c_str());
                }
            }
        }
    }
    std::printf("games per source (SourceForRom):\n");
    for (const auto& [name, count] : perSource)
        std::printf("  %-30s %7zu\n", name.c_str(), count);
    std::printf("  %-30s %7zu\n", "(no source)", withoutSource);
    std::printf("two games of a system sharing a ROM path: %zu\n", duplicates);
    std::printf("added %zu, updated %zu, excluded %zu; %zu problem(s)\n", imported->applied.created, imported->applied.updated, imported->applied.excluded, imported->problems.size());
    std::size_t shown = 0;
    for (const ImportProblem& problem : imported->problems)
    {
        if (++shown > 20)
            break;
        std::printf("  problem: %s\n", problem.Text().c_str());
    }
    std::printf("wall time %.1f s (load, import, count); peak working set %.0f MB\n", seconds, PeakWorkingSetMegabytes());
    std::fflush(stdout);

    CHECK(duplicates == 0);
    CHECK_FALSE(imported->failed);
    CHECK_FALSE(imported->cancelled);
}

TEST_CASE("Filter By List File can be planned on a real project in memory (only with RETRO_REAL_PROJECT and RETRO_REAL_TOPLISTS)")
{
    const std::string folder = EnvironmentValue("RETRO_REAL_PROJECT");
    const std::string listsFolder = EnvironmentValue("RETRO_REAL_TOPLISTS");
    if (folder.empty() || listsFolder.empty())
        return;

    const std::filesystem::path assets = RETRO_ASSETS_DIR;
    std::expected<RetroSystemTable, Error> table = RetroSystemTable::Load(assets / "Data" / "Systems.json");
    REQUIRE_MESSAGE(table.has_value(), (table ? "" : table.error().ToString()));
    GDDocument document("RealProject");
    GDLoader loader(GDDescription::Instance());
    const std::expected<void, Error> loaded = loader.LoadProject(document, std::filesystem::path(folder));
    REQUIRE_MESSAGE(loaded.has_value(), (loaded ? "" : loaded.error().ToString()));

    std::shared_ptr<const LaunchBoxNameIndex> index;
    bool indexTried = false;
    for (const std::string systemId : {"snes", "nes"})
    {
        const RetroSystem* system = nullptr;
        if (const RetroSystems* systems = SystemsOf(document))
        {
            for (const auto& child : systems->Children())
            {
                if (child->Name() == systemId)
                    system = dynamic_cast<const RetroSystem*>(child.get());
            }
        }
        if (system == nullptr)
        {
            std::printf("RETRO_REAL_TOPLISTS: the project has no system '%s'\n", systemId.c_str());
            continue;
        }
        const RetroSystemInfo* info = table->Find(systemId);
        const std::filesystem::path listFile = TopListLocator::Find(std::filesystem::path(listsFolder), systemId, info != nullptr ? info->displayName : std::string());
        if (listFile.empty())
        {
            std::printf("RETRO_REAL_TOPLISTS: no list for '%s' in the folder\n", systemId.c_str());
            continue;
        }
        ListFilterRequest request;
        request.system = system->Id();
        request.listFile = listFile;
        const std::expected<ListFilterSnapshot, Error> snapshot = ListFilterSnapshotBuilder::Build(document, request, *table);
        REQUIRE_MESSAGE(snapshot.has_value(), (snapshot ? "" : snapshot.error().ToString()));
        const std::expected<ListFile, Error> list = ListFileReader::Read(listFile);
        REQUIRE_MESSAGE(list.has_value(), (list ? "" : list.error().ToString()));

        auto started = std::chrono::steady_clock::now();
        const ListFilterPlan titles = ListFilterPlanner::Plan(*snapshot, *list, nullptr, nullptr);
        const double titleSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        const ListFilterResult& c = titles.counts;
        std::printf("RETRO_REAL_TOPLISTS %s (title scores): %zu games, list of %zu entries (%zu duplicate lines): matched %zu, unmatched %zu, low confidence %zu, "
                    "included %zu, excluded %zu, MaxGamesToKeep %zu (cut by it: %zu), changes %zu; plan %.3f s\n",
                    systemId.c_str(), c.gamesLooked, list->entries.size(), list->duplicateLines, c.matched, c.unmatched.size(), c.lowConfidence.size(), c.included, c.excluded,
                    c.maxGamesToKeep, c.cutByLimit, titles.changes.size(), titleSeconds);

        // Invariants of any plan.
        CHECK(c.matched + c.unmatched.size() == list->entries.size());
        CHECK(c.included + c.excluded == c.gamesLooked);
        CHECK(c.matched <= c.gamesLooked);
        CHECK(c.lowConfidence.size() <= c.matched);
        CHECK_FALSE(titles.cancelled);
        // A second plan over the same snapshot gives the same counts.
        const ListFilterPlan again = ListFilterPlanner::Plan(*snapshot, *list, nullptr, nullptr);
        CHECK(again.counts.matched == c.matched);
        CHECK(again.changes.size() == titles.changes.size());

        // The LaunchBox folder of the project's scrape cache, else the folder RETRO_REAL_LAUNCHBOX names (read only either way).
        std::filesystem::path launchBox = snapshot->launchBoxFolder;
        if (const std::string named = EnvironmentValue("RETRO_REAL_LAUNCHBOX"); !named.empty())
            launchBox = named;
        if (!indexTried && !launchBox.empty() && LaunchBoxIndexBuilder::HasData(launchBox))
        {
            indexTried = true;
            started = std::chrono::steady_clock::now();
            const auto built = LaunchBoxIndexBuilder::Build(launchBox, nullptr);
            const double buildSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
            if (built)
            {
                index = *built;
                std::printf("RETRO_REAL_TOPLISTS LaunchBox index: %zu games, %zu name keys, %zu arcade files, built in %.1f s; peak working set %.0f MB\n", index->GameCount(),
                            index->NameKeyCount(), index->ArcadeFileCount(), buildSeconds, PeakWorkingSetMegabytes());
            }
            else
                std::printf("RETRO_REAL_TOPLISTS LaunchBox index did not build: %s\n", built.error().ToString().c_str());
        }
        if (index != nullptr)
        {
            started = std::chrono::steady_clock::now();
            const ListFilterPlan ids = ListFilterPlanner::Plan(*snapshot, *list, index.get(), nullptr);
            const double idSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
            const ListFilterResult& d = ids.counts;
            std::printf("RETRO_REAL_TOPLISTS %s (LaunchBox ids too): matched %zu (%zu by id, %zu by title), unmatched %zu, low confidence %zu, included %zu, excluded %zu; plan %.3f s\n",
                        systemId.c_str(), d.matched, d.matchedByLaunchBox, d.matchedByTitle, d.unmatched.size(), d.lowConfidence.size(), d.included, d.excluded, idSeconds);
            CHECK(d.matched + d.unmatched.size() == list->entries.size());
            CHECK(d.included + d.excluded == d.gamesLooked);
        }
    }
    std::fflush(stdout);
}
