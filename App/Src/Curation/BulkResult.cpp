#include "Curation/BulkResult.h"

#include <format>

#include "Curation/BulkCommandNames.h"

namespace RetroManager
{

std::string BulkResult::TotalText() const
{
    const std::string_view label = BulkCommandNames::Label(kind);
    if (cancelled)
        return std::format("{}: cancelled; the project was not changed", label);
    std::string text;
    if (BulkCommandNames::IsOrdering(kind))
        text = systemsReordered == 0 ? std::format("{}: nothing to change in {} {}", label, systemsLooked, systemsLooked == 1 ? "system" : "systems")
                                     : std::format("{}: {} of {} systems reordered", label, systemsReordered, systemsLooked);
    else
        text = gamesChanged == 0 ? std::format("{}: nothing to change in {} games", label, gamesLooked)
                                 : std::format("{}: {} of {} games changed", label, gamesChanged, gamesLooked);
    if (skipped != 0)
        text += std::format("; {} skipped because the project changed", skipped);
    return text;
}

} // namespace RetroManager
