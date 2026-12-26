#pragma once

#include <atomic>
#include <iosfwd>
#include <mutex>

namespace RetroManager
{

// What a command of RetroImageTool talks to: the streams (the program passes the console, the tests pass string streams), the cancel
// flag (the console handler sets it on Ctrl+C) and whether progress is wanted. Standard output carries only JSON lines (or the bytes
// of `cat`); everything else goes to `err`.
struct ImageToolContext
{
    ImageToolContext(std::ostream& outStream, std::ostream& errStream, std::istream& inStream, const std::atomic<bool>* cancelFlag)
        : out(outStream), err(errStream), in(inStream), cancel(cancelFlag)
    {
    }
    ImageToolContext(const ImageToolContext&) = delete;
    ImageToolContext& operator=(const ImageToolContext&) = delete;

    std::ostream& out;
    std::ostream& err;
    std::istream& in;
    // May be null.
    const std::atomic<bool>* cancel;
    bool quiet = false;
    // The progress thread and the main thread both write to `err`.
    std::mutex errMutex;

    bool Cancelled() const { return cancel != nullptr && cancel->load(); }
};

} // namespace RetroManager
