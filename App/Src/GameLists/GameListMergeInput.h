#pragma once

#include <set>
#include <string>
#include <vector>

#include "GameLists/GameListMergeGame.h"

namespace RetroManager
{

// What a game list merge works from.
struct GameListMergeInput
{
    // The text of the gamelist.xml that is at the destination; ignored when `hasExisting` is false.
    std::string existingText;
    bool hasExisting = false;
    // The project's games for this system.
    std::vector<GameListMergeGame> games;
    // Keep the device's play state (play count, last played, game time, hidden, favourite, kid game, multi-disk) on entries that exist.
    bool keepDeviceState = true;
    // Write the media tags (the destination takes media).
    bool writeMedia = true;
    // Paths below the system folder ("a/b.sfc", no "./") of files an earlier export wrote and that are now gone from the destination:
    // the ROM files among them, and all of them. An entry whose path is a retired ROM file (or a folder with one in it) and that no
    // project game claims is removed; a tag whose path is a retired file is removed from an entry.
    std::set<std::string> retiredRomFiles;
    std::set<std::string> retiredFiles;
};

} // namespace RetroManager
