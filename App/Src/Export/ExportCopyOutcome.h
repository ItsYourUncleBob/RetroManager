#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

enum class ExportCopyStatus
{
    // The file is at its place, complete.
    Copied,
    // The cancel flag stopped it; nothing is left behind.
    Cancelled,
    // Something that is not ours is in the way (an Add found a file); nothing was changed.
    Conflict,
    // See `error`; nothing is left behind and an old file at the target is untouched.
    Failed,
};

struct ExportCopyOutcome
{
    // Cancelled until a copy says otherwise: a task that never ran has this outcome.
    ExportCopyStatus status = ExportCopyStatus::Cancelled;
    std::string error;
    // The file at the target, as it is now (Copied).
    std::uint64_t size = 0;
    std::int64_t time = 0;
};

} // namespace RetroManager
