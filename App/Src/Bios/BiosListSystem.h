#pragma once

#include <string>
#include <vector>

#include "Bios/BiosListFile.h"

namespace RetroManager
{

// A heading of a BIOS list and the files under it.
struct BiosListSystem
{
    // As written, without the colon ("Nintendo Gameboy Advance").
    std::string heading;
    std::vector<BiosListFile> files;
};

} // namespace RetroManager
