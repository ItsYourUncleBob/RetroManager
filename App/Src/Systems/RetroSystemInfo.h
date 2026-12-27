#pragma once

#include <string>
#include <vector>

namespace RetroManager
{

// What kind of machine a system is. Stored in Systems.json by name.
enum class RetroSystemCategory
{
    Console,
    Handheld,
    Computer,
    Arcade,
    Engine
};

// One entry of Systems.json (plan 6). A plain value.
struct RetroSystemInfo
{
    // Stable text id, the Batocera folder name (snes). Lowercase [a-z0-9_-].
    std::string id;
    // The integer the old platform enum had; stored in the scrape cache and never changed.
    int cacheId = 0;
    std::string displayName;
    std::string manufacturer;
    RetroSystemCategory category = RetroSystemCategory::Console;
    int screenScraperId = 0;
    std::vector<std::string> launchBoxNames;
    // The names a Batocera share's bios/readme.txt gives this system in its headings ("Nintendo Gameboy Advance"); optional.
    std::vector<std::string> biosListNames;
    std::string pixelcadeId;
    // Lowercase, each with its leading dot.
    std::vector<std::string> extensions;
    bool isArcade = false;
    bool usesMameDeps = false;
};

} // namespace RetroManager
