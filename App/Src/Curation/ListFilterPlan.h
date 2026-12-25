#pragma once

#include <vector>

#include "Curation/ListFilterChange.h"
#include "Curation/ListFilterTypes.h"

namespace RetroManager
{

// What ListFilterPlanner worked out. Only games that change are in `changes`: running the filter again with the same list plans nothing.
struct ListFilterPlan
{
    std::vector<ListFilterChange> changes;
    // The counts of the result that the planner knows (the games and entries, not the apply).
    ListFilterResult counts;
    // Set when the planner was cancelled: the plan is incomplete and must not be applied.
    bool cancelled = false;
};

} // namespace RetroManager
