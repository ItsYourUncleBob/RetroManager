#pragma once

#include <cstddef>
#include <vector>

#include "GameLists/SourceGameListSystemResult.h"

namespace RetroManager
{

// What Write Gamelist To Source did, one result per system in the order written.
struct SourceGameListReport
{
    std::vector<SourceGameListSystemResult> systems;
    bool cancelled = false;

    [[nodiscard]] std::size_t WrittenSystems() const;
    [[nodiscard]] std::size_t SkippedSystems() const;
    [[nodiscard]] std::size_t GamesWritten() const;
};

} // namespace RetroManager
