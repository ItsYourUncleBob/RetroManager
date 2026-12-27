#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

#include "Export/ExportRunPlan.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// What the executor and its tasks share (the tasks never refer to the executor). The sources are opened once per worker thread and
// source, so that each worker has its own reader of an image (reads of one image file are serialised inside a reader; two readers on two
// threads do not wait for each other).
class ExportExecutorState
{
public:
    ExportExecutorState(std::shared_ptr<const ExportRunPlan> plan, bool verify) : plan(std::move(plan)), verify(verify) {}

    const std::shared_ptr<const ExportRunPlan> plan;
    const bool verify;
    std::atomic<bool> cancelled {false};
    std::atomic<std::uint64_t> bytesDone {0};

    // The source of the calling thread; null (with the reason in `problem`) when it cannot be opened.
    [[nodiscard]] std::shared_ptr<const FileSource> SourceForThisThread(std::size_t sourceIndex, std::string& problem);

private:
    struct Slot
    {
        std::shared_ptr<const FileSource> source;
        std::string problem;
    };
    std::mutex m_mutex;
    std::map<std::pair<std::thread::id, std::size_t>, Slot> m_slots;
};

} // namespace RetroManager
