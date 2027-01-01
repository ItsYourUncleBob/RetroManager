#pragma once

#include <set>
#include <string>

#include "GDWorkerTask.h"
#include "Hashing/ChecksumPlan.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// The first step of Write Missing Checksums: reads the game lists of a source and says what could be filled. Reads the lists and the
// sizes and times of files; writes nothing.
//
// Left out: arcade systems, entries without a path, paths that lead outside the system folder, files that are missing, folders, and
// files that only name other files (.m3u, .cue, .gdi, .scummvm, .daphne). A list that is not UTF-8 or does not parse is a problem.
class SourceChecksumLook
{
public:
    SourceChecksumLook() = delete;

    // Why nothing may be written into the source, empty when it may. Asks only whether the folder is there.
    [[nodiscard]] static std::string Refusal(const ImportSourceInfo& source);
    // The ids of the arcade systems of the table.
    [[nodiscard]] static std::set<std::string> ArcadeSystems(const RetroSystemTable& table);
    // A refused source gives a plan with the refusal as its error. May run on a worker: `task` (may be null) is asked
    // between systems whether to stop.
    [[nodiscard]] static ChecksumPlan Look(const ImportSourceInfo& source, const std::set<std::string>& arcade, const GenericData::GDWorkerTask* task = nullptr);
};

} // namespace RetroManager
