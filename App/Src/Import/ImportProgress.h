#pragma once

#include <cstddef>
#include <string>

namespace RetroManager
{

// What an asynchronous command is doing, for a progress bar and its label.
struct ImportProgress
{
    enum class Phase
    {
        Idle,
        Reading,
        Planning,
        Applying,
        Done
    };
    Phase phase = Phase::Idle;
    // "Reading snes in Share Folder", "Adding games ...".
    std::string label;
    std::size_t done = 0;
    std::size_t total = 0;
};

} // namespace RetroManager
