#pragma once

#include <string>
#include <vector>

#include "GameLists/GameListEntry.h"

namespace RetroManager
{

// The content of one gamelist.xml.
struct GameList
{
    // The system name of the <provider> element, when there is one.
    std::string platform;
    // The <game> elements in file order.
    std::vector<GameListEntry> games;
    // The <folder> elements in file order.
    std::vector<GameListEntry> folders;
};

} // namespace RetroManager
