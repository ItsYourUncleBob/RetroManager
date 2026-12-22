#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

// One ROM to hash.
struct RomHashRequest
{
    // The key in the ROM index: the same text for the same file every time ("snes/Example Quest.zip").
    std::string key;
    // The file in the source ("/roms/snes/Example Quest.zip").
    std::string sharePath;
    std::uint64_t size = 0;
    std::int64_t modifiedTime = 0;
};

} // namespace RetroManager
