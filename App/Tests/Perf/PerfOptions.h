#pragma once

#include <expected>
#include <filesystem>
#include <string>

namespace RetroManagerPerf
{

enum class PerfPhase
{
    All,        // build, save, then run the load phase in a child process
    LoadChange  // internal: load a saved project, change one game, save, undo
};

// The command line of RetroManagerPerf.
struct PerfOptions
{
    int systems = 40;
    int games = 1250;
    int media = 6;
    // Games per system that get a ScraperGame with media; negative = all.
    int scrapedGames = -1;
    // Keep the generated project folder instead of deleting it.
    bool keep = false;
    // Also time reading and parsing every file on one thread (diagnostic).
    bool breakdown = false;
    PerfPhase phase = PerfPhase::All;
    // The project folder (set by the parent for the load phase).
    std::filesystem::path folder;
    // Folder with Data/Systems.json.
    std::filesystem::path assets;

    // An error text for a bad command line.
    static std::expected<PerfOptions, std::string> Parse(int argc, char** argv);
    static std::string Usage();
};

} // namespace RetroManagerPerf
