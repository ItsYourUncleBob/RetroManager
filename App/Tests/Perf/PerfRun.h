#pragma once

#include <expected>
#include <string>

#include "Perf/PerfOptions.h"

namespace RetroManagerPerf
{

// The measurement phases. Each prints its results through PerfReport; an error text means the phase could not run.
class PerfRun
{
public:
    PerfRun() = delete;

    // Builds the generated project, saves it to a scratch folder, runs the load phase in a child process (so that the peak memory of
    // the load is its own) and deletes the folder unless options.keep.
    static std::expected<void, std::string> RunAll(const PerfOptions& options);

    // Loads the project in options.folder, changes one property of one game, saves, undoes it.
    static std::expected<void, std::string> RunLoadAndChange(const PerfOptions& options);
};

} // namespace RetroManagerPerf
