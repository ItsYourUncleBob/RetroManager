#pragma once

#include <cstdint>

#include "UniqueId.h"

namespace RetroManager
{

// What Filter By List File does to one game: the values it ends with (IsIncluded and OurRanking), applied where they differ.
struct ListFilterChange
{
    GenericData::UniqueId gameId;
    bool include = false;
    // The rank of the list entry the game matched (0 is the first line), or -1.
    std::int32_t ranking = -1;
};

} // namespace RetroManager
