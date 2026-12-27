#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

struct ExportProgress
{
    enum class Phase
    {
        // Copying files.
        Copying,
        // Removing files, writing game lists, saving the manifest.
        Finishing,
        Done,
    };

    Phase phase = Phase::Copying;
    std::size_t filesDone = 0;
    std::size_t filesTotal = 0;
    std::uint64_t bytesDone = 0;
    std::uint64_t bytesTotal = 0;
    // The file that was finished last.
    std::string lastPath;
};

} // namespace RetroManager
