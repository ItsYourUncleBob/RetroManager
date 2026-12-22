#pragma once

#include <chrono>

namespace RetroManagerPerf
{

// Seconds since construction (or the last Restart).
class PerfTimer
{
public:
    PerfTimer() { Restart(); }
    void Restart() { m_start = std::chrono::steady_clock::now(); }
    double Seconds() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - m_start).count(); }

private:
    std::chrono::steady_clock::time_point m_start;
};

} // namespace RetroManagerPerf
