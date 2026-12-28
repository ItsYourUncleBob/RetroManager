#include "Export/ExportRunPlan.h"

#include <format>

#include "Browser/BrowserFormat.h"

namespace RetroManager
{

std::size_t ExportRunPlan::GameListsToWrite() const
{
    std::size_t count = 0;
    for (const ExportGameListWork& work : gameLists)
    {
        if (work.action == ExportAction::Add || work.action == ExportAction::Replace)
            ++count;
    }
    return count;
}

bool ExportRunPlan::IsEmpty() const
{
    return added == 0 && replaced == 0 && removed == 0 && forgotten == 0 && GameListsToWrite() == 0;
}

bool ExportRunPlan::HasFailureProblem() const
{
    for (const ExportProblem& problem : problems)
    {
        if (problem.isFailure)
            return true;
    }
    return false;
}

std::string ExportRunPlan::SizeText(std::uint64_t bytes, bool estimated)
{
    return (estimated ? "about " : "") + BrowserFormat::Size(bytes);
}

std::size_t ExportRunPlan::PublishedToCopy() const
{
    std::size_t count = 0;
    for (const ExportRunPlanItem& item : items)
    {
        const bool copied = item.action == ExportAction::Add || item.action == ExportAction::Replace;
        if (copied && item.role == ExportFileRole::Media && (item.origin.kind == ExportOriginKind::CacheFile || item.origin.kind == ExportOriginKind::PlaceFile))
            ++count;
    }
    return count;
}

std::string ExportRunPlan::SummaryText() const
{
    std::uint64_t replaceBytes = 0;
    std::uint64_t addBytes = 0;
    bool replaceEstimated = false;
    bool addEstimated = false;
    for (const ExportRunPlanItem& item : items)
    {
        if (item.action == ExportAction::Replace)
        {
            replaceBytes += item.size;
            replaceEstimated = replaceEstimated || item.sizeEstimated;
        }
        else if (item.action == ExportAction::Add)
        {
            addBytes += item.size;
            addEstimated = addEstimated || item.sizeEstimated;
        }
    }
    std::string text = std::format("add {} file(s) ({}), replace {} ({}), remove {} ({}), keep {}", added, SizeText(addBytes, addEstimated), replaced, SizeText(replaceBytes, replaceEstimated),
                                   removed, BrowserFormat::Size(bytesToRemove), kept);
    if (conflicts != 0)
        text += std::format(", {} in the way", conflicts);
    text += std::format("; {} game list(s) to write", GameListsToWrite());
    return text;
}

} // namespace RetroManager
