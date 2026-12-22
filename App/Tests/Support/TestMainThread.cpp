#include "Support/TestMainThread.h"

#include <thread>

namespace RetroManagerTests
{

bool TestMainThread::DrainUntil(GenericData::GDMainThreadQueue& queue, const bool* done, std::chrono::seconds timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!*done && std::chrono::steady_clock::now() < deadline)
    {
        if (queue.Drain() == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    queue.Drain();
    return *done;
}

} // namespace RetroManagerTests
