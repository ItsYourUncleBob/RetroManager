#pragma once

#include <cstddef>
#include <string>

namespace RetroManager
{

// One list that was written.
struct ChecksumWritten
{
    std::string folderName;
    std::size_t entries = 0;
    // The file name of the copy of the old list, beside it.
    std::string backupName;
};

} // namespace RetroManager
