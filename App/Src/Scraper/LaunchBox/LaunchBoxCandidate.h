#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

// One image LaunchBox offers for a game (what the old ResolvedImage held for LaunchBox).
struct LaunchBoxCandidate
{
    // Where to download it.
    std::string url;
    // The file name of the record (a GUID and an extension).
    std::string fileName;
    // The decimal CRC-32 of the file, or empty when the record has none.
    std::string crc;
    // The raw <Region> text, empty when the record has none; LaunchBoxRegions::Matches ranks it.
    std::string region;
    std::int32_t databaseId = 0;
    // The raw <Type> text ("Box - Front").
    std::string typeName;
};

} // namespace RetroManager
