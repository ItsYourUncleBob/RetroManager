// An optional test of a real collection. It runs only when the environment variable RETRO_REAL_PROJECT names a project folder, and then
// loads that project, runs Import Data in memory and prints what it found. Nothing is saved and nothing is written to any source: Import
// Data only reads (the ROM index is written by hashing alone, and this test never hashes). Without the variable it returns at once and
// prints nothing.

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

#include "Data/Games/GamesData.h"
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
