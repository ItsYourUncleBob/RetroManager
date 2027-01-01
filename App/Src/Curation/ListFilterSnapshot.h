#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "Data/RetroEnums.h"
#include "UniqueId.h"

namespace RetroManager
{

// A game as Filter By List File sees it: plain values, taken on the main thread (the model is never touched off it).
struct ListFilterGameInfo
{
    GenericData::UniqueId id;
    std::string name;
    // The ROM file as the game names it; its file name without the extension is a second title of the game.
    std::string romPath;
    // The name a DAT file gave the game (Identify Games), or empty.
    std::string identifiedName;
    // The Region property (codes such as "us, eu").
    std::string region;
    bool isIncluded = false;
    std::int32_t ourRanking = -1;
};

// What the filter works from: the system and its games, and where the LaunchBox data is.
struct ListFilterSnapshot
{
    GenericData::UniqueId systemId;
    // The system's name in the project, and its system-table id.
    std::string systemName;
    std::string systemFolder;
    bool isArcade = false;
    // The LaunchBox platform names of the system (Systems.json).
    std::vector<std::string> platforms;
    // 0: no limit.
    std::int32_t maxGamesToKeep = 0;
    // ScraperConfig's RegionPriority: the region preferred when several ROMs of a title match.
    std::vector<RegionEnum> regionPriority;
    // `{ScrapeCacheRoot}/LaunchBox`, or empty when the project names no scrape cache folder.
    std::filesystem::path launchBoxFolder;
    std::filesystem::path listFile;
    // The games the filter decides about: not those of a source with NewGamesNotIncluded, which `leftAlone` counts.
    std::vector<ListFilterGameInfo> games;
    std::size_t leftAlone = 0;
};

} // namespace RetroManager
