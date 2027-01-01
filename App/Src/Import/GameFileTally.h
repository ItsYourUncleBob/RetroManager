#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Import/GameFileDecision.h"

namespace RetroManager
{

// How many files an import left out (or imported as unsure) for one reason, with the first few names, over all systems.
struct GameFileTally
{
    static constexpr std::size_t MaxNames = 5;

    GameFileReason reason = GameFileReason::Game;
    std::size_t count = 0;
    std::vector<std::string> names;
};

} // namespace RetroManager
