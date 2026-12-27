#include "Export/ExportRunResult.h"

#include <format>

#include "Browser/BrowserFormat.h"

namespace RetroManager
{

std::string ExportRunResult::ModeName(ExportMode mode)
{
    switch (mode)
    {
    case ExportMode::Everything:
        return "Export Data";
    case ExportMode::ChangesOnly:
        return "Export New Data";
    case ExportMode::MetadataOnly:
        return "Export Metadata Only";
    case ExportMode::GamelistsOnly:
        return "Export Gamelists";
    }
    return "Export";
}

std::string ExportRunResult::SummaryText() const
{
    if (!error.empty() && added + replaced + removed == 0)
        return "Export failed: " + error;
    std::string text = std::format("copied {} file(s) ({}), replaced {}, removed {}, kept {}", added + replaced, BrowserFormat::Size(bytesCopied), replaced, removed, kept);
    text += std::format("; {} game list(s) written", gameListsWritten);
    if (conflicts != 0)
        text += std::format("; {} file(s) in the way left alone", conflicts);
    if (!failures.empty())
        text += std::format("; {} failure(s)", failures.size());
    if (cancelled)
        text += "; cancelled";
    else if (failed && failures.empty())
        text += "; failed";
    return text;
}

std::string ExportRunResult::LastExportText(std::int64_t nowSeconds) const
{
    return std::format("{} {}: {}", BrowserFormat::Time(nowSeconds), ModeName(mode), SummaryText());
}

} // namespace RetroManager
