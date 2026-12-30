#pragma once

#include <cstddef>
#include <string>

#include "GameLists/SourceGameListOutcome.h"

namespace RetroManager
{

// The result for one system of one source.
struct SourceGameListSystemResult
{
    std::string sourceName;
    std::string systemFolder;
    // The system's folder in the source (UTF-8, generic form); empty when the source folder itself is missing.
    std::string folder;
    SourceGameListOutcome outcome = SourceGameListOutcome::Skipped;
    // Why nothing was written (Skipped); empty otherwise.
    std::string reason;
    SourceGameListBackup backup = SourceGameListBackup::NoOriginal;
    std::size_t gamesWritten = 0;
    // Games left out because their ROM is not in the folder.
    std::size_t gamesWithoutRom = 0;
    // Media tags left out because the file is not in the folder.
    std::size_t mediaMissing = 0;
    // Games of the source that are not included in the project.
    std::size_t gamesExcluded = 0;
};

} // namespace RetroManager
