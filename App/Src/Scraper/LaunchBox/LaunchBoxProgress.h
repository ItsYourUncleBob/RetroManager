#pragma once

#include <atomic>
#include <cstdint>

#include "GDHttpProgress.h"

namespace RetroManager
{

// What a LaunchBox job is doing now.
enum class LaunchBoxPhase : int
{
    Idle,
    Downloading,
    Unpacking,
    LoadingIndex,
    ReadingData,
    SavingIndex,
    Done
};

// How far a LaunchBox job has come; the job updates it, the UI reads it from the main thread (a progress dialog polls it). Every field
// is atomic. bytesReceived and bytesTotal (the HTTP client's own progress record, which the download hands to it) are the bytes of the
// current phase: bytes received, bytes unpacked or bytes of Metadata.xml read; the total is 0 while unknown.
struct LaunchBoxProgress : GenericData::GDHttpProgress
{
    std::atomic<int> phase = static_cast<int>(LaunchBoxPhase::Idle);

    void Set(LaunchBoxPhase next, std::uint64_t doneBytes = 0, std::uint64_t totalBytes = 0)
    {
        bytesReceived = doneBytes;
        bytesTotal = totalBytes;
        phase = static_cast<int>(next);
    }
    LaunchBoxPhase Phase() const { return static_cast<LaunchBoxPhase>(phase.load()); }
    std::uint64_t Done() const { return bytesReceived.load(); }
    std::uint64_t Total() const { return bytesTotal.load(); }
};

} // namespace RetroManager
