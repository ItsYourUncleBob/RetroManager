#pragma once

#include <string>
#include <vector>

namespace RetroManager
{

// One file a BIOS list names for a system.
struct BiosListFile
{
    // Relative to the share, '/' separated, as listed ("bios/example_bios.bin").
    std::string path;
    // The MD5 values the list accepts for it, lower case; empty when the list gives none.
    std::vector<std::string> md5;
};

} // namespace RetroManager
