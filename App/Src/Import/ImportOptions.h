#pragma once

namespace RetroManager
{

// Switches of the import rules that are not settings of a source. The defaults are the old behaviour.
struct ImportOptions
{
    // Import Data looks for a game that no source lists under the same base name with another extension ("Game.pbp" now "Game.chd").
    bool relinkByBaseName = true;
};

} // namespace RetroManager
