#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "Import/ImportGameValues.h"
#include "Import/ImportMediaKinds.h"

namespace RetroManager
{

// One `BatoceraGame` of an old project as plain values, exactly as the file holds them (the dates and media paths are normalised by the converter).
// `values` is the stage 3 import's value type; its source ids stay empty here, the old ids of the sources are in `mediaSourceIds`.
struct LegacyGame
{
    ImportGameValues values;
    bool isIncluded = false;
    bool makeFavorite = false;
    bool makeKidGame = false;
    std::int32_t ourRanking = -1;
    // The old UniqueId of the source each file came from; 0 for none.
    std::uint64_t romSourceId = 0;
    std::array<std::uint64_t, ImportMediaKinds::Count> mediaSourceIds{};
    // The item name of the old tree (`GDEName`): the game's name made unique.
    std::string itemName;
};

} // namespace RetroManager
