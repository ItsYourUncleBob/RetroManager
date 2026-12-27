#pragma once

#include <cstddef>
#include <vector>

#include "Export/ExportProblem.h"
#include "Export/ExportWantedFile.h"

namespace RetroManager
{

// What BiosPlanner found the destination should have: the files to add to the wanted ones of the export, what it has to say, and the counts.
struct BiosPlan
{
    // Role Bios, below "bios/" at the destination.
    std::vector<ExportWantedFile> files;
    std::vector<ExportProblem> problems;
    // A source that was to give BIOS files could not be read: "not found" may only mean "not available", so the export removes nothing.
    bool sourceFailure = false;

    // Console BIOS: files the lists name for the exported systems, how many a source has, how many none has.
    std::size_t consoleListed = 0;
    std::size_t consoleFound = 0;
    std::size_t consoleMissing = 0;
    // Arcade: the dependency sets games need (each once), how many a source has, how many none has.
    std::size_t arcadeSets = 0;
    std::size_t arcadeFound = 0;
    std::size_t arcadeMissing = 0;
    // True when the lists name MD5 values for files (they are not checked).
    std::size_t listedWithHashes = 0;
};

} // namespace RetroManager
