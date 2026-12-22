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
    // The private bytes (committed memory that belongs to this process alone), in bytes.
    static unsigned long long PrivateBytes();
    // The bytes in use in the process heaps, summed over the allocated blocks (a heap walk: slow with a large heap; for perf tools only).
    // The difference to PrivateBytes is memory the allocator holds but has not handed out.
    static unsigned long long HeapLiveBytes();
    // The CPU model name as the system reports it (empty when unknown).
    static std::string CpuName();
    // Runs this program again with `arguments` (inheriting the console) and waits; returns its exit code, or -1 when it did not start.
    static int RunSelf(const std::vector<std::string>& arguments);
};

} // namespace RetroManagerPerf
