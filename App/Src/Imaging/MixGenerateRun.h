#pragma once

#include <atomic>

#include "Imaging/MixGenerateTypes.h"

namespace RetroManager
{

// The work of a generate run (plan 5.7, stage 8): composes and writes the pictures of a snapshot, removes the pictures that no layout can make now,
// and keeps the tag index of each system. Blocking and thread-safe: it works on a number of threads of its own and reads only the snapshot (plain data,
// made by MixGenerator::BuildSnapshot on the main thread); it never touches the model, so generating never changes the project.
//
// Per output: Generate composes the active level and writes the PNG atomically (a failed write leaves the old file), then records the tag. If the
// picture cannot be composed (a source file cannot be decoded) the old picture is removed too, as it cannot be current. Remove deletes the file.
// UpToDate and CannotBuild do nothing. A folder that cannot be created or written is a failure in the report. After the workers have finished the
// index of every system that changed is read again, updated and written atomically.
//
// Cancelling (the flag) is prompt: no new output is started and the outputs not looked at are counted in the report.
class MixGenerateRun
{
public:
    MixGenerateRun() = delete;

    [[nodiscard]] static MixGenerateReport Run(const MixGenerateSnapshot& snapshot, const std::atomic<bool>& cancel, MixGenerateProgress* progress = nullptr,
                                               int workers = 0);
};

} // namespace RetroManager
