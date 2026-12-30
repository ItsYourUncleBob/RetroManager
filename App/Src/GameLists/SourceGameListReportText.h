#pragma once

#include <string>
#include <vector>

#include "GameLists/SourceGameListReport.h"
#include "GameLists/SourceGameListSnapshot.h"

namespace RetroManager
{

// The words the user reads for Write Gamelist To Source: the question before it and the report after it.
class SourceGameListReportText
{
public:
    SourceGameListReportText() = delete;

    // The confirmation question: how many systems and games, in which folders, and that gamelist.xml files that are there are replaced.
    [[nodiscard]] static std::string Question(const SourceGameListSnapshot& snapshot);

    // The report, one line per entry. The first line is the summary; a system that was written is one line; a system that was skipped is a line
    // that starts "  skipped:" (the Output panel shows those as warnings).
    [[nodiscard]] static std::vector<std::string> Format(const SourceGameListReport& report);
    // One line for the status bar.
    [[nodiscard]] static std::string Summary(const SourceGameListReport& report);
};

} // namespace RetroManager
