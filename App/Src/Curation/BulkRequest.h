#pragma once

#include <vector>

#include "Curation/BulkCommandKind.h"
#include "Curation/BulkOptions.h"
#include "UniqueId.h"

namespace RetroManager
{

// What a bulk command works on: every game of `systems`, plus the single `games` (property commands only; the ordering commands take
// systems). A game whose system is in `systems` is counted once.
struct BulkRequest
{
    BulkCommandKind kind = BulkCommandKind::IncludeAll;
    std::vector<GenericData::UniqueId> systems;
    std::vector<GenericData::UniqueId> games;
    BulkOptions options;
};

} // namespace RetroManager
