#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace RetroManager
{

// What applying a plan to the project did.
struct ImportApplyResult
{
    std::size_t created = 0;
    // Of the created games, those added not included (their source has NewGamesNotIncluded).
    std::size_t createdNotIncluded = 0;
    // Games with at least one property changed, and the number of properties changed.
    std::size_t updated = 0;
    std::size_t propertiesChanged = 0;
    std::size_t excluded = 0;
    // Items of the plan that were not applied because the project changed after it was made (the system or the game is gone, the user
    // edited the property meanwhile). `notes` says which, up to MaxNotes of them.
    std::size_t skipped = 0;
    std::vector<std::string> notes;

    static constexpr std::size_t MaxNotes = 50;
};

} // namespace RetroManager
