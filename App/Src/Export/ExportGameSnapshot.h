#pragma once

#include "Import/ImportGameValues.h"
#include "UniqueId.h"

namespace RetroManager
{

// An included game of the project as the export sees it.
struct ExportGameSnapshot
{
    GenericData::UniqueId id;
    // Every property of the game (the import's value record; it also holds the media paths and the sources they came from).
    ImportGameValues values;
    bool makeFavorite = false;
    bool makeKidGame = false;
};

} // namespace RetroManager
