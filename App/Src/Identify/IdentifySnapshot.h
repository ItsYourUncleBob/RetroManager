#pragma once

#include <optional>
#include <string>
#include <vector>

#include "Data/RetroEnums.h"
#include "UniqueId.h"

namespace RetroManager
{

// A game as Identify Games needs to see it: plain values, taken on the main thread (the model is never touched off it).
struct IdentifyGameInfo
{
    GenericData::UniqueId id;
    // Index into IdentifySnapshot::systems.
    std::size_t system = 0;
    // The item name now.
    std::string name;
    // The ROM file as the game names it (relative to the system folder); the default name and the set name come from it (IdentifyGameKeys).
    std::string romPath;
    // The hashes as the game stores them (a gamelist may have written them in upper case); IdentifyGameKeys normalises them.
    std::string crc32;
    std::string md5;
    std::string sha1;
    // What an earlier identification left.
    std::string identifiedName;
    std::string identifiedBy;
    DumpStatus dumpStatus = DumpStatus::NotChecked;
    // Where the name came from, when MetadataOrigins says.
    std::optional<MetadataOrigin> nameOrigin;
};

struct IdentifySystemInfo
{
    GenericData::UniqueId id;
    // The folder name (the system-table id).
    std::string folderName;
    bool isArcade = false;
};

// What the identification works from: the systems and their games, and where the DAT files are.
struct IdentifySnapshot
{
    std::vector<IdentifySystemInfo> systems;
    std::vector<IdentifyGameInfo> games;
    std::vector<std::string> datPaths;
    std::string libretroPath;
    // The folder of the project file: relative paths are relative to it.
    std::string projectFolder;
};

} // namespace RetroManager
