#pragma once

#include <chrono>

#include "GDMainThreadQueue.h"

namespace RetroManagerTests
{

// Drains a main thread queue by hand while waiting for a worker pool, as a headless tool would.
class TestMainThread
{
public:
    TestMainThread() = delete;

    // Drains the queue until `*done` is true or `timeout` passes; returns `*done`.
    static bool DrainUntil(GenericData::GDMainThreadQueue& queue, const bool* done, std::chrono::seconds timeout = std::chrono::seconds(60));
};

} // namespace RetroManagerTests
