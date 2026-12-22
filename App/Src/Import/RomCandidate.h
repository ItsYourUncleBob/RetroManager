#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

// A file found by the folder scan that may be a game.
struct RomCandidate
{
    // Relative to the system's folder, with '/' ("Game.sfc", "Disc Game/Disc Game.cue"): what a game's RomPath is made from.
    std::string relativePath;
    // The same in the source ("/roms/snes/Game.sfc").
    std::string sharePath;
    std::uint64_t size = 0;
    // Seconds since 1970, 0 when the source does not know.
    std::int64_t modifiedTime = 0;
    // The file name without its extension.
    std::string defaultName;
};

} // namespace RetroManager
