#pragma once

#include <string>
#include <vector>

#include "Import/Legacy/LegacyReport.h"

namespace RetroManager
{

// The report of an import as text: lines for the Output panel and the one-line summary for the status bar. No instances.
class LegacyReportText
{
public:
    LegacyReportText() = delete;

    // The one line: what came across and how much was left out.
    [[nodiscard]] static std::string Summary(const LegacyReport& report);
    // The whole report, one entry per line: the summary, a line of counts per kind, then every skipped or not carried reason (lines that start with
    // `  skipped:`), the unknown classes and properties, and the notes.
    [[nodiscard]] static std::vector<std::string> Format(const LegacyReport& report);
};

} // namespace RetroManager
