#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "Import/ImportListRead.h"
#include "Import/RomScanResult.h"

namespace RetroManager
{

// Adds to the entries of a game list the ROMs a folder scan found that the list does not cover (a stock list may name only a few of the
// ROMs of a system; EmulationStation shows every ROM file and uses the list for metadata).
class ImportScanMerge
{
public:
    ImportScanMerge() = delete;

    // The form of a ROM path in which two paths are compared: '\' as '/', no leading "./" or '/', no trailing '/'. Case is kept (a disk
    // image is case-sensitive, and the planner matches ROM paths exactly).
    [[nodiscard]] static std::string CoverKey(std::string_view path);

    // For each scanned ROM (playlist members included, marked as such) that no entry of `read` covers, appends an entry (fromScan, "./<relative path>", the default name). A ROM is
    // covered when an entry has the same CoverKey, or when an entry names a folder above it (a game that is a folder). Returns how many
    // were appended. The entries already in `read` are not changed.
    static std::size_t AddUncovered(ImportListRead& read, const RomScanResult& scan);

    // Records on each entry of `read` what makes it a part of another game: named by a playlist (`links`), in the folder of an arcade
    // set (`arcade` systems; set names compare in lower case), or the roms/<name>.zip beside a <name>.daphne; and whether that playlist
    // or owner is listed in the game list too. No I/O.
    static void MarkParts(ImportListRead& read, const std::vector<RomPlaylistLink>& links, bool arcade);
};

} // namespace RetroManager
