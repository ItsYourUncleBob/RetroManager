#pragma once

#include <string>
#include <string_view>

#include "Export/RomArtifactSet.h"
#include "Sources/FileSource.h"
#include "Sources/MemFileTree.h"

namespace RetroManager
{

// What has to be copied to give a game its ROM (ported from the old BatoceraGame::CollectRomArtifacts and the ROM loop of
// BatoceraRomsExporter). Pure over a source and a MemFileTree of the system's folder in it: it asks the tree about files and reads only
// the playlists. Rules, by the ROM's kind:
//   - system "daphne": the "<name>.daphne" folder and "roms/<name>.zip";
//   - ".scummvm": the folder the id file is in (the id file alone when it is at the system root);
//   - ".m3u": the playlist and the discs it names; a disc in a folder other than the playlist's brings the whole folder;
//   - ".cue" and ".gdi": the sheet, the tracks it names (the old exporter relied on the sibling folder), and the sibling folder;
//   - a folder (a folder game such as "Game.ps3"): the whole folder;
//   - anything else: the file, and a sibling folder named like it when there is one.
// Entries that leave the system's folder are refused with a note, as the old exporter did.
class RomArtifacts
{
public:
    RomArtifacts() = delete;

    // `systemFolder` is the system's folder name; `romPath` is the game's RomPath ("./a/b.sfc"); `tree` is the system's folder in `source`
    // (the root of the tree is the system's directory).
    [[nodiscard]] static RomArtifactSet Collect(std::string_view systemFolder, std::string_view romPath, const FileSource& source, const MemFileTree& tree);

    // The game list's text for a path to the clean path below the system folder ("./a\b.sfc" gives "a/b.sfc"); empty when it is not
    // one (absolute, leaves the folder).
    [[nodiscard]] static std::string CleanGameListPath(std::string_view text);
};

} // namespace RetroManager
