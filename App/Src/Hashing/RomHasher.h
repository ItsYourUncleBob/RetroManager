#pragma once

#include <expected>
#include <string_view>

#include "Error.h"
#include "Hashing/RomHashOptions.h"
#include "Hashing/RomHashResult.h"
#include "IReadSource.h"
#include "Systems/RetroSystemInfo.h"

namespace RetroManager
{

// CRC-32, MD5 and SHA-1 of a ROM, through an IReadSource (a file of a disk image, a local file, memory).
//
// A file whose name ends in ".zip" and that is a readable zip with exactly one file entry (folder entries do not count) is hashed
// by that entry's uncompressed bytes, streamed through ZipReader::ReadEntryTo: nothing large is held in memory, whatever the
// size of the entry. Every other file is hashed as it is: other containers (.7z, .gz, .chd), zips with no entry or several, and zips
// that cannot be read (the problem is recorded in the result, the hashes are those of the file).
//
// Arcade systems (RetroSystemInfo::isArcade) are identified by set name and are not hashed: ShouldHash says so.
//
// One call is for one thread and one source object; any number of calls may run at once on different sources.
class RomHasher
{
public:
    RomHasher() = delete;

    // False for arcade systems.
    [[nodiscard]] static bool ShouldHash(const RetroSystemInfo& system) { return !system.isArcade; }

    // `fileName` (the name with its extension; a path is fine) only decides whether the zip rule applies. An Error is a read failure or
    // a cancel (message "Cancelled").
    [[nodiscard]] static std::expected<RomHashResult, GenericData::Error> Hash(GenericData::IReadSource& source, std::string_view fileName,
                                                                               const RomHashOptions& options = {});
};

} // namespace RetroManager
