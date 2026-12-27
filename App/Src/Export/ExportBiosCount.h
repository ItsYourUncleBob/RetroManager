#pragma once

#include <cstddef>
#include <string>

namespace RetroManager
{

// How many of the BIOS files a list names for one system a source has ("psx: 4 of 7 listed BIOS files found").
struct ExportBiosCount
{
    std::string system;
    std::size_t listed = 0;
    std::size_t found = 0;

    [[nodiscard]] std::string Text() const { return system + ": " + std::to_string(found) + " of " + std::to_string(listed) + " listed BIOS files found"; }
};

} // namespace RetroManager
