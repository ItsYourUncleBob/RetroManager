#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Data/RetroEnums.h"
#include "Systems/RetroSystemInfo.h"

namespace RetroManager
{

// What the resolver is asked for: one image kind of one game of one system.
struct LaunchBoxRequest
{
    // The LaunchBox platform names of the system, in the order they are tried (Systems.json LaunchBoxNames). Empty: LaunchBox has nothing
    // for this system and nothing is found.
    std::vector<std::string> platformNames;
    // True for an arcade system (Systems.json IsArcade): the ROM name is tried before the game name.
    bool isArcade = false;
    // The name of the game as the project has it (UTF-8).
    std::string gameName;
    // The ROM file name up to its first '.', lower case (LaunchBoxNameKey::RomBaseName); only used for arcade systems.
    std::string romBaseName;
    GameImageMediaType mediaType = GameImageMediaType::BoxFront;
    // The region order of this request; empty: the resolver's own (the project's RegionPriority).
    std::vector<RegionEnum> regionPriority;

    // A request for a game of a system.
    [[nodiscard]] static LaunchBoxRequest For(const RetroSystemInfo& system, std::string gameName, std::string_view romPath, GameImageMediaType mediaType,
                                              std::vector<RegionEnum> regionPriority = {});
};

} // namespace RetroManager
