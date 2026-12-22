#pragma once

namespace RetroManager
{

// What the hashes of a ROM were computed from.
enum class RomHashedPart
{
    // The bytes of the file itself.
    File,
    // The uncompressed bytes of the only file entry of a zip.
    ZipEntry,
};

} // namespace RetroManager
