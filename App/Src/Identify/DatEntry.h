#pragma once

#include <string>
#include <vector>

#include "Identify/DatRom.h"

namespace RetroManager
{

// One <game>, <machine> or game ( ... ) of a DAT file: the name (the set name of an arcade DAT), the description and the ROMs.
struct DatEntry
{
    std::string name;
    std::string description;
    std::string cloneOf;
    std::vector<DatRom> roms;
};

} // namespace RetroManager
