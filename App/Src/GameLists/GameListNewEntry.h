#pragma once

#include <string>

namespace RetroManager
{

// A <game> to add to a gamelist.xml (GameListEntryAppender). Text as it is (not escaped); empty values are left out.
struct GameListNewEntry
{
    // "./Game.sfc".
    std::string path;
    std::string name;
    std::string crc32;
    std::string md5;
};

} // namespace RetroManager
