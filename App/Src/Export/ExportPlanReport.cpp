#include "Export/ExportPlanReport.h"

#include <format>
#include <system_error>

#include "Browser/BrowserFormat.h"
#include "Export/ExportRunResult.h"

namespace RetroManager
{

namespace
{

// The counts of one kind of file.
struct Area
{
    std::size_t add = 0;
    std::size_t replace = 0;
    std::size_t remove = 0;
    std::size_t keep = 0;
    std::size_t conflict = 0;
    std::uint64_t addBytes = 0;
    std::uint64_t replaceBytes = 0;
    std::uint64_t removeBytes = 0;

    bool Any() const { return add + replace + remove + keep + conflict != 0; }
};

std::string AreaText(const char* name, const Area& area)
{
    std::string text = std::format("{}: add {} ({}), replace {} ({}), remove {} ({}), keep {}", name, area.add, BrowserFormat::Size(area.addBytes), area.replace,
                                   BrowserFormat::Size(area.replaceBytes), area.remove, BrowserFormat::Size(area.removeBytes), area.keep);
    if (area.conflict != 0)
        text += std::format(", {} in the way", area.conflict);
    return text;
}

} // namespace

std::string ExportPlanReport::KindName(ExportProblemKind kind)
{
    switch (kind)
    {
    case ExportProblemKind::SourceUnavailable:
        return "source unavailable";
    case ExportProblemKind::MissingInSource:
        return "not in a source";
    case ExportProblemKind::DuplicateDestination:
        return "same path twice";
    case ExportProblemKind::InvalidPath:
        return "invalid path";
    case ExportProblemKind::Conflict:
        return "file in the way";
    case ExportProblemKind::ChangedAtDestination:
        return "changed at destination";
    case ExportProblemKind::GameListUnreadable:
        return "game list unusable";
    case ExportProblemKind::Note:
        return "note";
    }
    return "note";
}

bool ExportPlanReport::IsSerious(const ExportProblem& problem)
{
    if (problem.isFailure)
        return true;
    switch (problem.kind)
    {
    case ExportProblemKind::SourceUnavailable:
    case ExportProblemKind::DuplicateDestination:
    case ExportProblemKind::InvalidPath:
    case ExportProblemKind::Conflict:
    case ExportProblemKind::ChangedAtDestination:
    case ExportProblemKind::GameListUnreadable:
        return true;
    case ExportProblemKind::MissingInSource:
    case ExportProblemKind::Note:
        return false;
    }
    return false;
}

std::optional<std::uint64_t> ExportPlanReport::FreeSpaceAt(const std::filesystem::path& folder)
{
    std::error_code ec;
    const std::filesystem::space_info info = std::filesystem::space(folder, ec);
    if (ec || info.available == static_cast<std::uintmax_t>(-1))
        return std::nullopt;
    return static_cast<std::uint64_t>(info.available);
}

ExportPlanReport ExportPlanReport::Build(const ExportRunPlan& plan, std::optional<std::uint64_t> freeBytes)
{
    ExportPlanReport report;
    report.title = std::format("{} to '{}'", ExportRunResult::ModeName(plan.mode), plan.destinationName);
    report.nothingToDo = plan.IsEmpty();
    report.removesFiles = plan.removed != 0;
    report.bytesToWrite = plan.bytesToCopy;
    report.freeBytes = freeBytes;

    Area roms;
    Area media;
    Area bios;
    for (const ExportRunPlanItem& item : plan.items)
    {
        Area* area = nullptr;
        switch (item.role)
        {
        case ExportFileRole::Rom:
        case ExportFileRole::Artifact:
        case ExportFileRole::Text:
            area = &roms;
            break;
        case ExportFileRole::Media:
            area = &media;
            break;
        case ExportFileRole::Bios:
            area = &bios;
            break;
        case ExportFileRole::GameList:
        case ExportFileRole::Backup:
            break;
        }
        if (area == nullptr)
            continue;
        switch (item.action)
        {
        case ExportAction::Add:
            ++area->add;
            area->addBytes += item.size;
            break;
        case ExportAction::Replace:
            ++area->replace;
            area->replaceBytes += item.size;
            break;
        case ExportAction::Remove:
            ++area->remove;
            area->removeBytes += item.size;
            break;
        case ExportAction::Keep:
            ++area->keep;
            break;
        case ExportAction::Conflict:
            ++area->conflict;
            break;
        case ExportAction::Forget:
            break;
        }
    }

    report.lines.push_back(std::format("Destination: {}", plan.destinationName));
    report.lines.push_back(std::format("Folder: {}", plan.root.generic_string()));
    report.lines.push_back(std::format("Mode: {}", ExportRunResult::ModeName(plan.mode)));
    if (roms.Any())
        report.lines.push_back(AreaText("ROMs and ROM sets", roms));
    if (media.Any())
        report.lines.push_back(AreaText("Media", media));
    if (bios.Any())
        report.lines.push_back(AreaText("BIOS files", bios));
    std::size_t listsWritten = 0;
    std::size_t listsKept = 0;
    std::size_t entriesAdded = 0;
    std::size_t entriesUpdated = 0;
    std::size_t entriesRemoved = 0;
    for (const ExportGameListWork& work : plan.gameLists)
    {
        if (work.action == ExportAction::Add || work.action == ExportAction::Replace)
        {
            ++listsWritten;
            entriesAdded += work.entriesAdded;
            entriesUpdated += work.entriesUpdated;
            entriesRemoved += work.entriesRemoved;
        }
        else
            ++listsKept;
    }
    if (listsWritten + listsKept != 0)
    {
        report.lines.push_back(std::format("Game lists: write {} (entries: {} added, {} updated, {} removed), keep {}", listsWritten, entriesAdded, entriesUpdated, entriesRemoved,
                                           listsKept));
    }
    if (plan.forgotten != 0)
        report.lines.push_back(std::format("{} file(s) the manifest knows are gone or changed at the destination and are no longer tracked", plan.forgotten));
    report.lines.push_back(std::format("To write: {}{}", BrowserFormat::Size(plan.bytesToCopy), freeBytes ? std::format(", free at the destination: {}", BrowserFormat::Size(*freeBytes)) : std::string()));
    if (freeBytes && *freeBytes < plan.bytesToCopy)
    {
        report.doesNotFit = true;
        report.lines.push_back(std::format("WARNING: the files to write ({}) do not fit in the free space ({})", BrowserFormat::Size(plan.bytesToCopy), BrowserFormat::Size(*freeBytes)));
    }
    if (plan.removed != 0)
        report.lines.push_back(std::format("{} file(s) written by an earlier export are no longer wanted and will be removed ({})", plan.removed, BrowserFormat::Size(plan.bytesToRemove)));
    if (report.nothingToDo)
        report.lines.push_back("Nothing to do: the destination is up to date.");

    for (const ExportProblem& problem : plan.problems)
    {
        ProblemRow row;
        row.kind = KindName(problem.kind);
        row.where = problem.system.empty() ? problem.path : (problem.path.empty() ? problem.system : problem.system + ": " + problem.path);
        row.message = problem.message;
        row.serious = IsSerious(problem);
        report.hasSeriousProblems = report.hasSeriousProblems || row.serious;
        report.problems.push_back(std::move(row));
    }
    return report;
}

} // namespace RetroManager
