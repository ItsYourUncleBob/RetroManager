#pragma once

#include <string>
#include <unordered_set>

#include "Identify/IdentifyStringHash.h"

namespace RetroManager
{

// The keys the games in scope can be found by: what a DAT file entry must match to be worth keeping. The hashes are lower-case hex of
// full width; the set names are lower case. Built once on the main thread and then only read by the workers.
struct IdentifyWanted
{
    using KeySet = std::unordered_set<std::string, IdentifyStringHash, std::equal_to<>>;

    KeySet sha1;
    KeySet md5;
    KeySet crc32;
    // The base names of the ROM files of arcade games ("sf2" for sf2.zip), lower case.
    KeySet setNames;

    [[nodiscard]] bool IsEmpty() const { return sha1.empty() && md5.empty() && crc32.empty() && setNames.empty(); }
};

} // namespace RetroManager
