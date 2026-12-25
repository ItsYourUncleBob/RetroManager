#pragma once

#include <vector>

#include "Identify/IdentifyChange.h"
#include "Identify/IdentifyTypes.h"

namespace RetroManager
{

// What IdentifyPlanner worked out. Only games that change are in `changes`: a second run over the same DAT files plans nothing.
struct IdentifyPlan
{
    std::vector<IdentifyChange> changes;
    // The counts of the result that the planner knows (the games, not the files).
    std::vector<IdentifySystemSummary> systems;
    std::size_t gamesLooked = 0;
    std::size_t known = 0;
    std::size_t unknown = 0;
    std::size_t withoutHashes = 0;
    std::size_t renamed = 0;
    std::size_t namesKept = 0;
    std::size_t duplicateNames = 0;
    // Set when the planner was cancelled: the plan is incomplete and must not be applied.
    bool cancelled = false;
};

} // namespace RetroManager
