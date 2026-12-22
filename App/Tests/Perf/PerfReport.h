#pragma once

#include <string_view>

namespace RetroManagerPerf
{

// The output: plain lines "name: value unit", flushed at once (a child process writes to the same console).
class PerfReport
{
public:
    PerfReport() = delete;

    static void Line(std::string_view name, double value, std::string_view unit, int decimals = 3);
    static void Line(std::string_view name, long long value, std::string_view unit);
    static void Line(std::string_view name, std::string_view value);
};

} // namespace RetroManagerPerf
