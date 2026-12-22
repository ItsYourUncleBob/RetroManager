#pragma once

#include <cstdint>
#include <string>

#include "BlockHasher.h"
#include "Hashing/RomHashedPart.h"

namespace RetroManager
{

// The hashes of one ROM and where they came from.
struct RomHashResult
{
    // CRC-32, MD5, SHA-1 (lower-case hex) and the number of bytes hashed (the uncompressed size for a zip entry).
    GenericData::HashResult hashes;
    RomHashedPart hashed = RomHashedPart::File;
    // The name of the zip entry when hashed is ZipEntry, else empty.
    std::string entryName;
    // The size of the file itself.
    std::uint64_t fileSize = 0;
    // Set when the file looked like a zip but could not be read as one and was hashed as a file ("not a valid zip: ..."); else empty.
    std::string problem;
};

} // namespace RetroManager
