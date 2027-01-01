#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "BlockHasher.h"

namespace RetroManager
{

// One file of a game that merge-apply handles.
struct MergeApplyFile
{
    std::string source;
    std::string target;
    std::filesystem::path local;
    std::uint64_t size = 0;
    // The target is there with the same content.
    bool present = false;
    // The target is there with other content.
    bool conflict = false;
    // The hashes of the file, once known.
    GenericData::HashResult hashes;
};

} // namespace RetroManager
