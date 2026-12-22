#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace RetroManagerPerf
{

// Windows process facts and child processes.
class PerfProcess
{
public:
    PerfProcess() = delete;

    // The highest working set of this process so far, in bytes (0 when unavailable).
    static unsigned long long PeakWorkingSetBytes();
    // The current working set, in bytes.
    static unsigned long long WorkingSetBytes();
    // The CPU model name as the system reports it (empty when unknown).
    static std::string CpuName();
    // Runs this program again with `arguments` (inheriting the console) and waits; returns its exit code, or -1 when it did not start.
    static int RunSelf(const std::vector<std::string>& arguments);
};

} // namespace RetroManagerPerf
