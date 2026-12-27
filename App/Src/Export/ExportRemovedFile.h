#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

// A file an export deleted from the destination, for the log: what it belonged to (empty for a record made before that was recorded;
// then the system is the one the path names) and the path below the destination's root.
struct ExportRemovedFile
{
    std::string system;
    std::string game;
    std::string path;
    std::uint64_t size = 0;
};

} // namespace RetroManager
