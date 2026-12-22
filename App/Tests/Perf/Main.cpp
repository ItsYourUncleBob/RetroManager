// RetroManagerPerf: measures building, saving, loading and changing a generated project of the size plan 5.5 asks about.
// Not part of the normal test run. Output: plain lines "name: value unit".
#include <cstdio>
#include <string>

#include "Data/RetroDescriptionWidgets.h"
#include "Perf/PerfOptions.h"
#include "Perf/PerfRun.h"

int main(int argc, char** argv)
{
    using namespace RetroManagerPerf;
    RetroManager::RetroDescriptionWidgets::Register();
    const std::expected<PerfOptions, std::string> options = PerfOptions::Parse(argc, argv);
    if (!options)
    {
        std::fprintf(stderr, "%s\n", options.error().c_str());
        return 2;
    }
    std::expected<void, std::string> result;
    try
    {
        result = options->phase == PerfPhase::All ? PerfRun::RunAll(*options) : PerfRun::RunLoadAndChange(*options);
    }
    catch (const std::exception& exception)
    {
        std::fprintf(stderr, "error: %s\n", exception.what());
        return 1;
    }
    if (!result)
    {
        std::fprintf(stderr, "error: %s\n", result.error().c_str());
        return 1;
    }
    return 0;
}
