#pragma once

#include <atomic>

#include "Export/ExportSnapshot.h"
#include "Export/ExportWanted.h"
#include "Import/ImportSourceSet.h"

namespace RetroManager
{

// Asks the sources what exists of what the project wants exported (reads only; worker-safe: it touches no model). For each game of each
// system it finds the source that holds the ROM (the one the game was imported from first, then the ROM sources in priority order, then
// a file with the same base name), collects the files of its ROM set (RomArtifacts), and finds the source files of its media. It also
// lists each system's text files. Sizes and modification times are those the sources report now.
//
// ROMs come from sources with UseForRoms, media from the source a game recorded and then from sources with UseForMetaData (the old
// exporter's rule). Everything is gathered whatever the mode and the destination's flags; the planner narrows it.
class ExportGatherer
{
public:
    ExportGatherer() = delete;

    // `sources` is the set made from snapshot.sources. `cancel` may be null; a cancelled gather returns what it has.
    [[nodiscard]] static ExportWanted Gather(const ExportSnapshot& snapshot, const ImportSourceSet& sources, const std::atomic<bool>* cancel);
};

} // namespace RetroManager
