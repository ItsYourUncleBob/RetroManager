#pragma once

#include "Import/ImportGameValues.h"

namespace RetroManager
{

// One included game of a folder source as Write Gamelist To Source writes it: the project's values, with only the media the source itself
// holds (the paths of media that came from another source, and custom tags, are left out).
struct SourceGameListGame
{
    ImportGameValues values;
    bool makeFavorite = false;
    bool makeKidGame = false;
};

} // namespace RetroManager
