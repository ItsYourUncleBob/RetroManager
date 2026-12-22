#include "Browser/ExportResult.h"

#include <format>

#include "Browser/BrowserFormat.h"

namespace RetroManager
{

std::string ExportResult::SummaryText() const
{
    if (failed)
        return "Export failed: " + error;
    std::string text = cancelled ? "Export cancelled: " : "Export: ";
    text += std::format("{} file(s), {} written", filesWritten, BrowserFormat::Size(bytesWritten));
    if (foldersCreated != 0)
        text += std::format(", {} folder(s)", foldersCreated);
    if (!skipped.empty())
        text += std::format(", {} skipped", skipped.size());
    if (!failures.empty())
        text += std::format(", {} failed", failures.size());
    for (const std::string& line : skipped)
        text += "\n  skipped: " + line;
    for (const std::string& line : failures)
        text += "\n  failed: " + line;
    return text;
}

} // namespace RetroManager
