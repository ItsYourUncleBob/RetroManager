#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Curation/BulkCommandKind.h"

namespace RetroManager
{

// What a bulk command did.
struct BulkResult
{
    BulkCommandKind kind = BulkCommandKind::IncludeAll;
    bool cancelled = false;
    std::size_t systemsLooked = 0;
    std::size_t gamesLooked = 0;
    // Games whose property changed; systems whose games were reordered.
    std::size_t gamesChanged = 0;
    std::size_t systemsReordered = 0;
    // Changes not applied because the game or system is no longer in the project.
    std::size_t skipped = 0;
    std::vector<std::string> notes;
    // The per-system lines of the plan.
    std::vector<std::string> lines;
    double applySeconds = 0.0;

    // The total as one sentence: "Exclude All: 412 games changed in 3 systems" or "... nothing to change".
    [[nodiscard]] std::string TotalText() const;
};

} // namespace RetroManager
