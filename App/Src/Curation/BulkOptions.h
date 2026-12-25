#pragma once

#include <string>
#include <vector>

namespace RetroManager
{

// The settings of Exclude Low Rated (the page "Retro Manager" of the options; the planner takes a copy, so it needs no editor).
struct BulkOptions
{
    // Games with a Rating below this are excluded (the old tool: 0.4).
    float lowRatedBelow = 0.4f;
    // A game whose developer or publisher contains one of these words (any case) is never excluded as low rated. Empty entries are ignored.
    std::vector<std::string> keepCompanies = DefaultKeepCompanies();
    // A game with Rating 0 has no rating. The old tool excluded such games (0 is below 0.4); here they are kept unless this is set.
    bool excludeUnrated = false;

    [[nodiscard]] static std::vector<std::string> DefaultKeepCompanies() { return {"Nintendo", "Sega", "Namco", "Capcom", "Atari", "SNK", "Taito", "Data East"}; }
};

} // namespace RetroManager
