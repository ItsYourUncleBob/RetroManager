#pragma once

#include <vector>

#include "GameLists/GameList.h"
#include "GameLists/GameListProblem.h"

namespace RetroManager
{

// What the reader returns: the list, and the problems found in single entries (the entries are in the list anyway).
struct GameListResult
{
    GameList list;
    std::vector<GameListProblem> problems;
};

} // namespace RetroManager
