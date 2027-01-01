#pragma once

#include <atomic>
#include <expected>
#include <string>
#include <string_view>

#include "Error.h"
#include "Import/RomScanOptions.h"
#include "Import/RomScanResult.h"
#include "Import/SystemFolderMap.h"
#include "Sources/FileSource.h"
#include "Systems/RetroSystemInfo.h"

namespace RetroManager
{

// Lists the files of a system's ROM folder that are games: the plain-folder import (a source without a gamelist.xml for the system).
//
// A file is a candidate when its last extension is one of the system's extensions (case-insensitive). The scan goes into sub-folders
// up to RomScanOptions::maxDepth and leaves out: names that start with '.', the folders of FolderSkipList (media, images, videos,
// manuals, downloaded_*, ...), gamelist.xml, folders that are symbolic links, and broken links. A folder "<name>.daphne" is a
// candidate (when the system lists .daphne) and is not searched. Every .m3u, .cue and .gdi is read, whether or not the system lists its
// type: the candidates it names move to RomScanResult::parts, and the playlist is a candidate itself when its type is listed or it
// names a candidate. A folder that does not exist is an empty result, not an Error; damage in the source is an Error; a sub-folder or playlist that
// cannot be read is a warning. A cancelled scan is an Error that says so.
//
// Reads the source only; safe from several threads, each with its own call.
class RomScanner
{
public:
    RomScanner() = delete;

    [[nodiscard]] static std::expected<RomScanResult, GenericData::Error> Scan(const FileSource& source, const RetroSystemInfo& system,
                                                                               const SystemFolderMap& folders = {}, const RomScanOptions& options = {},
                                                                               const std::atomic<bool>* cancel = nullptr);

    // The name a ROM file gets as a game when nothing better is known: the file name without its last extension ("Game.sfc" -> "Game";
    // ".hidden" stays whole). RomCandidate::defaultName is this.
    [[nodiscard]] static std::string DefaultNameOf(std::string_view fileName);
    // The same for a game's RomPath ("./Disc Game/Disc Game.cue" -> "Disc Game"): the part after the last slash or backslash.
    [[nodiscard]] static std::string DefaultNameOfRomPath(std::string_view romPath);
};

} // namespace RetroManager
