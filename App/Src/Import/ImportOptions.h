#pragma once

#include <string>
#include <vector>

namespace RetroManager
{

// Switches of the import rules that are not settings of a source. The defaults are the old behaviour.
struct ImportOptions
{
    // A gamelist entry without a <desc> is a BIOS or device set, not a game, and is skipped (the old rule; the plan keeps it as an option,
    // default on). Entries found by a folder scan have no description and are never skipped by it.
    bool skipEntriesWithoutDescription = true;
    // A ROM path that contains one of these texts is skipped.
    std::vector<std::string> skipRomPathContaining{"ar_sprg.zip"};
    // Import Data looks for a game that no source lists under the same base name with another extension ("Game.pbp" now "Game.chd").
    bool relinkByBaseName = true;
};

} // namespace RetroManager
