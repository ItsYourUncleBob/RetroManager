#pragma once

#include <string>
#include <vector>

#include "Import/Legacy/LegacyGame.h"

namespace RetroManager
{

// One `BatoceraSystem` of an old project: its roms folder name (the item name), its flags and its games in file order.
struct LegacySystem
{
    std::string name;
    bool isIncluded = false;
    int maxGamesToKeep = 0;
    // True when the object was found inside another system (an old leftover); the converter merges it by name anyway.
    bool wasNested = false;
    std::vector<LegacyGame> games;
};

} // namespace RetroManager
