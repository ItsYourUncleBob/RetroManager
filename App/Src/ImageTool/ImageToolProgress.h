#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

#include "ImageTool/ImageToolContext.h"

namespace RetroManager
{

// Progress on standard error: a line at most every second while a command runs (files done of total, bytes, megabytes a second),
// from a thread of its own that only reads the counters. Nothing at all with --quiet, and nothing for a run shorter than a second.
// The counters are updated by the command's thread.
class ImageToolProgress
{
public:
    // A total of 0 means that it is not known.
    ImageToolProgress(ImageToolContext& context, std::uint64_t filesTotal, std::uint64_t bytesTotal);
    ~ImageToolProgress();
    ImageToolProgress(const ImageToolProgress&) = delete;
    ImageToolProgress& operator=(const ImageToolProgress&) = delete;

    void SetTotals(std::uint64_t filesTotal, std::uint64_t bytesTotal);
    void FileDone() { m_filesDone.fetch_add(1); }
    // The counter that sinks and hashers add to.
    std::atomic<std::uint64_t>* BytesCounter() { return &m_bytesDone; }
    std::uint64_t FilesDone() const { return m_filesDone.load(); }
    std::uint64_t BytesDone() const { return m_bytesDone.load(); }

    // The text of a progress line (public for the tests).
    [[nodiscard]] static std::string FormatLine(std::uint64_t filesDone, std::uint64_t filesTotal, std::uint64_t bytesDone, std::uint64_t bytesTotal,
                                                double megabytesPerSecond);

private:
    void Run();

    ImageToolContext& m_context;
    std::atomic<std::uint64_t> m_filesTotal;
    std::atomic<std::uint64_t> m_bytesTotal;
    std::atomic<std::uint64_t> m_filesDone{0};
    std::atomic<std::uint64_t> m_bytesDone{0};
    std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_stop = false;
    std::thread m_thread;
};

} // namespace RetroManager
