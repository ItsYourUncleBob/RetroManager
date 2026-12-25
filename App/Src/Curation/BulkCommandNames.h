#pragma once

#include <string_view>

#include "Curation/BulkCommandKind.h"

namespace RetroManager
{

// The texts of the bulk commands: the command id, the menu label, the undo text and the description.
class BulkCommandNames
{
public:
    BulkCommandNames() = delete;

    // "Retro.IncludeAll", "Retro.ExcludeLowRated" ...
    [[nodiscard]] static std::string_view Id(BulkCommandKind kind);
    // The label of the menu entry and the text of the undo step: "Include All", "Exclude Low Rated".
    [[nodiscard]] static std::string_view Label(BulkCommandKind kind);
    [[nodiscard]] static std::string_view Description(BulkCommandKind kind);
    // True for the commands that reorder the games of a system instead of changing properties.
    [[nodiscard]] static bool IsOrdering(BulkCommandKind kind);
};

} // namespace RetroManager
