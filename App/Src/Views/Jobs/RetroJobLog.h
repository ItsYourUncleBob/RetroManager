#pragma once

#include <string_view>

namespace RetroManager
{

// Writes what a command did to the log (the output panel): the first line of a summary as information, the continuation lines as
// information, and the lines that start with "  problem:", "  skipped:" or "  failed:" as warnings.
class RetroJobLog
{
public:
    RetroJobLog() = delete;

    static void WriteSummary(std::string_view text);
};

} // namespace RetroManager
