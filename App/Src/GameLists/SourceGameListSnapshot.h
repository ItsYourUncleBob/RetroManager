#pragma once

#include <vector>

#include "GameLists/SourceGameListSource.h"

namespace RetroManager
{

// What Write Gamelist To Source works from: the folder sources to write and their systems and games.
struct SourceGameListSnapshot
{
    std::vector<SourceGameListSource> sources;

    // The number of systems and of games over all sources.
    [[nodiscard]] std::size_t SystemCount() const;
    [[nodiscard]] std::size_t GameCount() const;
};

} // namespace RetroManager
