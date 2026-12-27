#pragma once

#include <string>

namespace RetroManager
{

// A game of the project that is not exported (left out itself, or in a system that is): only what is needed to put its name to a file of an
// earlier export whose manifest record does not say which game it belongs to.
struct ExportKnownGame
{
    // The system's folder name.
    std::string system;
    std::string name;
    // The game's ROM path as a clean path below the system's folder (RomArtifacts::CleanGameListPath); never empty.
    std::string romPath;
};

} // namespace RetroManager
