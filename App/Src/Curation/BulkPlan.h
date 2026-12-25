#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Curation/BulkCommandKind.h"
#include "UniqueId.h"

namespace RetroManager
{

// The boolean property of a game that a bulk command writes.
enum class BulkProperty
{
    IsIncluded,
    MakeFavorite,
    MakeKidGame
};

// One game whose property changes to `value` (only games whose value differs are planned).
struct BulkChange
{
    GenericData::UniqueId game;
    BulkProperty property = BulkProperty::IsIncluded;
    bool value = false;
};

// The new order of all the children of a system (the games in their new order; other children keep their places). Planned only when it
// differs from the present order.
struct BulkReorder
{
    GenericData::UniqueId system;
    std::vector<GenericData::UniqueId> order;
};

// What BulkPlanner worked out. A repeat run plans nothing.
struct BulkPlan
{
    BulkCommandKind kind = BulkCommandKind::IncludeAll;
    std::vector<BulkChange> changes;
    std::vector<BulkReorder> reorders;
    // One line per system looked at, such as "snes: 412 excluded, 316 kept" (also when nothing changes).
    std::vector<std::string> lines;
    std::size_t systemsLooked = 0;
    std::size_t gamesLooked = 0;

    // Steps of work the applier does: one per property change and one per game of a reordered system (a reorder is one command).
    [[nodiscard]] std::size_t Work() const
    {
        std::size_t work = changes.size();
        for (const BulkReorder& reorder : reorders)
            work += reorder.order.size();
        return work;
    }
    [[nodiscard]] bool IsEmpty() const { return changes.empty() && reorders.empty(); }
};

} // namespace RetroManager
