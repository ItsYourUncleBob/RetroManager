#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "GameLists/SourceGameListSystem.h"
#include "UniqueId.h"

namespace RetroManager
{

// One folder source as Write Gamelist To Source sees it: a plain value taken on the main thread.
struct SourceGameListSource
{
    GenericData::UniqueId id;
    // The item name of the source.
    std::string name;
    // The folder it reads (relative paths resolved against the project folder): "<folder>/roms/<system>" when "<folder>/roms" is a folder,
    // otherwise "<folder>/<system>", the layout of ShareFolder.
    std::filesystem::path location;
    // The systems that have games from this source, in project order.
    std::vector<SourceGameListSystem> systems;
};

} // namespace RetroManager
