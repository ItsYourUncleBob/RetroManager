#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include "GameLists/GameListEntry.h"
#include "Import/ImportMediaFile.h"
#include "Import/ImportProblem.h"

namespace RetroManager
{

// One entry a source lists for a system: from its gamelist.xml, or made from a file found by the folder scan.
struct ImportEntry
{
    GameListEntry entry;
    bool fromScan = false;
    // What the reader knows about the file (GameFileFacts): an .m3u, .cue or .gdi names it (and is listed too); it lies in the folder of
    // an arcade set, or is the ROM zip of a .daphne game (and that owner is listed too).
    bool namedByPlaylist = false;
    bool playlistListed = false;
    bool inSetFolder = false;
    bool daphneCompanion = false;
    bool ownerListed = false;
};

// What reading one source for one system produced: plain values, made on a worker and read by the planner.
struct ImportListRead
{
    // The source was read for this system at all (it takes part in the command).
    bool attempted = false;
    // The source could be opened.
    bool opened = false;
    // The source has this system: a gamelist.xml that was read, or a ROM folder that exists. Only then may a missing game count as
    // missing from the source.
    bool found = false;
    bool hasGameList = false;
    bool scanned = false;
    std::vector<ImportEntry> entries;
    // Media by ROM path (as written in the entry), for the metadata sources; only paths with at least one file are in it.
    std::unordered_map<std::string, std::vector<ImportMediaFile>> media;
    std::vector<ImportProblem> problems;
};

} // namespace RetroManager
