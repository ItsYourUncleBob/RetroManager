#include "Perf/PerfReport.h"

#include <cstdio>
#include <format>
#include <string>

namespace RetroManagerPerf
{

namespace
{

void Write(const std::string& text)
{
    std::fwrite(text.data(), 1, text.size(), stdout);
    std::fflush(stdout);
}

} // namespace

void PerfReport::Line(std::string_view name, double value, std::string_view unit, int decimals)
{
    Write(std::format("{}: {:.{}f} {}\n", name, value, decimals, unit));
}

void PerfReport::Line(std::string_view name, long long value, std::string_view unit)
{
    Write(std::format("{}: {} {}\n", name, value, unit));
}

void PerfReport::Line(std::string_view name, std::string_view value)
{
    Write(std::format("{}: {}\n", name, value));
}

} // namespace RetroManagerPerf
