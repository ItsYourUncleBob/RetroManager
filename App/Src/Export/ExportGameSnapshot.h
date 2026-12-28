#pragma once

#include <string>
#include <vector>

#include "Export/ExportPublishedMedia.h"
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
    // The game's media name (see MediaName), when it publishes anything and the name is usable.
    std::string mediaName;
    // What the game publishes (a slot with an output tag that resolves to a file); empty when the destination takes no media.
    std::vector<ExportPublishedMedia> published;
};

} // namespace RetroManager
