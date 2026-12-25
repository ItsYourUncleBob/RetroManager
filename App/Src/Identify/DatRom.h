#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

// One <rom> of a DAT entry. The hashes are normalised (lower-case hex, 8, 32 and 40 digits) or empty when the DAT does not give a usable one.
struct DatRom
{
    std::string name;
    // The size in bytes; -1 when the DAT does not give one.
    std::int64_t size = -1;
    std::string crc32;
    std::string md5;
    std::string sha1;
};

} // namespace RetroManager
