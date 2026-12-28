#include "Export/ExportPlanReport.h"

#include <algorithm>
#include <map>
#include <format>
#include <system_error>

#include "Browser/BrowserFormat.h"
#include "Export/ExportPathRules.h"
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
    // The sizes include the estimate of a composed picture.
    bool addEstimated = false;
    bool replaceEstimated = false;
    std::size_t composed = 0;

    bool Any() const { return add + replace + remove + keep + conflict != 0; }
};

std::string AreaText(const char* name, const Area& area)
{
    std::string text = std::format("{}: add {} ({}), replace {} ({}), remove {} ({}), keep {}", name, area.add, ExportRunPlan::SizeText(area.addBytes, area.addEstimated), area.replace,
                                   ExportRunPlan::SizeText(area.replaceBytes, area.replaceEstimated), area.remove, BrowserFormat::Size(area.removeBytes), area.keep);
    if (area.conflict != 0)
        text += std::format(", {} in the way", area.conflict);
    return text;
}

int GroupOf(ExportPlanRowAction action)
{
    return static_cast<int>(action);
}

struct RowOrder
{
    bool operator()(const ExportPlanRow& a, const ExportPlanRow& b) const
    {
        if (a.action != b.action)
            return GroupOf(a.action) < GroupOf(b.action);
        // Rows that belong to no system (media and BIOS totals, notes) come after the ones of a system.
        if (a.system.empty() != b.system.empty())
            return b.system.empty();
        if (a.system != b.system)
            return a.system < b.system;
        if (a.game != b.game)
            return a.game < b.game;
        return a.path < b.path;
    }
};

// A system the record did not name is the one the path is in.
std::string SystemOrPath(const std::string& system, const std::string& path)
{
    return system.empty() ? ExportPathRules::SystemOf(path) : system;
}

// The row of a file of the plan; kept files (and records that are only dropped) have none.
void AddItemRow(ExportPlanReport& report, const ExportRunPlanItem& item, std::vector<ExportPlanRow>& adds)
{
    ExportPlanRowAction action = ExportPlanRowAction::Keep;
    switch (item.action)
    {
    case ExportAction::Add:
        action = ExportPlanRowAction::Add;
        break;
    case ExportAction::Replace:
        action = ExportPlanRowAction::Replace;
        break;
    case ExportAction::Remove:
        action = ExportPlanRowAction::Remove;
        break;
    case ExportAction::Conflict:
        action = ExportPlanRowAction::Conflict;
        break;
    case ExportAction::Keep:
    case ExportAction::Forget:
        return;
    }
    ExportPlanRow row;
    row.action = action;
    row.kind = ExportPlanReport::RoleName(item.role);
    row.system = SystemOrPath(item.system, item.path);
    row.game = item.game;
    row.path = item.path;
    row.size = item.size;
    row.hasSize = true;
    row.sizeEstimated = item.sizeEstimated;
    row.detail = item.reason;
    // A mix picture is made by the export, not copied: its row says so.
    if (item.role == ExportFileRole::Media && item.origin.kind == ExportOriginKind::Composed && (action == ExportPlanRowAction::Add || action == ExportPlanRowAction::Replace))
    {
        row.kind = ExportPlanReport::MixPictureKind;
        row.composed = 1;
        if (action == ExportPlanRowAction::Add)
            row.detail = "composed from the mix";
    }
    // The additions are kept apart: when there are many they are shown as totals.
    (action == ExportPlanRowAction::Add ? adds : report.rows).push_back(std::move(row));
}

// The totals that stand for many additions: ROMs per system, one row for the media and one for the BIOS files.
std::vector<ExportPlanRow> SummarizeAdds(const std::vector<ExportPlanRow>& adds)
{
    std::map<std::string, ExportPlanRow> byKey;
    for (const ExportPlanRow& add : adds)
    {
        const bool media = add.kind == "media" || add.kind == ExportPlanReport::MixPictureKind;
        const bool bios = add.kind == "BIOS";
        const std::string key = media ? "2" : (bios ? "3" : "1" + add.system);
        ExportPlanRow& total = byKey[key];
        if (total.count == 1 && total.kind.empty())
        {
            total.action = ExportPlanRowAction::Add;
            total.kind = media ? "media" : (bios ? "BIOS" : "ROMs");
            total.system = media || bios ? std::string() : add.system;
            total.hasSize = true;
            total.count = 0;
            total.detail = "more than 25 files are added: the total is shown, not each file";
        }
        ++total.count;
        total.size += add.size;
        total.sizeEstimated = total.sizeEstimated || add.sizeEstimated;
        total.composed += add.composed;
    }
    std::vector<ExportPlanRow> result;
    for (auto& [key, total] : byKey)
    {
        total.path = std::format("{} files", total.count);
        if (total.composed != 0)
            total.detail += std::format("; {} of them {} composed by the export", total.composed, total.composed == 1 ? "is a mix picture" : "are mix pictures");
        result.push_back(std::move(total));
    }
    return result;
}

} // namespace

std::string ExportPlanReport::RoleName(ExportFileRole role)
{
    switch (role)
    {
    case ExportFileRole::Rom:
        return "ROM";
    case ExportFileRole::Artifact:
        return "ROM set file";
    case ExportFileRole::Media:
        return "media";
    case ExportFileRole::Text:
        return "text file";
    case ExportFileRole::Bios:
        return "BIOS";
    case ExportFileRole::GameList:
        return "game list";
    case ExportFileRole::Backup:
        return "backup";
    }
    return "file";
}

std::string ExportPlanReport::ProblemsHeadline() const
{
    std::string text = ProblemCount() == 0 ? std::string("No problems") : std::format("Problems and files in the way ({})", ProblemCount());
    if (noteCount != 0)
        text += std::format("; {} note(s) at the end of the list", noteCount);
    return text;
}

std::string ExportPlanReport::HiddenRowsText() const
{
    if (hiddenRows.empty())
        return {};
    return std::format("and {} more removals, replacements, files in the way and problems are not listed here; all of them are in the Output panel", hiddenRows.size());
}

std::vector<std::string> ExportPlanReport::HiddenRowLines() const
{
    std::vector<std::string> rowLines;
    rowLines.reserve(hiddenRows.size());
    for (const ExportPlanRow& row : hiddenRows)
    {
        std::string line = std::format("  {}: {}", ExportPlanRowActions::Name(row.action), row.path.empty() ? row.detail : row.path);
        if (!row.system.empty())
            line += " (" + row.system + (row.game.empty() ? std::string() : ", " + row.game) + ")";
        if (!row.path.empty() && !row.detail.empty())
            line += ": " + row.detail;
        rowLines.push_back(std::move(line));
    }
    return rowLines;
}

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
    case ExportProblemKind::MissingBios:
        return "Missing BIOS";
    case ExportProblemKind::BiosSetup:
        return "BIOS setup";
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
    case ExportProblemKind::MissingBios:
        return true;
    case ExportProblemKind::MissingInSource:
    case ExportProblemKind::BiosSetup:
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

ExportPlanReport ExportPlanReport::Build(const ExportRunPlan& plan, std::optional<std::uint64_t> freeBytes, std::size_t changeLimit)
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
    std::vector<ExportPlanRow> adds;
    for (const ExportRunPlanItem& item : plan.items)
    {
        AddItemRow(report, item, adds);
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
            area->addEstimated = area->addEstimated || item.sizeEstimated;
            break;
        case ExportAction::Replace:
            ++area->replace;
            area->replaceBytes += item.size;
            area->replaceEstimated = area->replaceEstimated || item.sizeEstimated;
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
    const std::size_t published = plan.PublishedToCopy();
    if (published != 0 || plan.composedToCopy != 0)
    {
        std::string text = "Published media:";
        if (published != 0)
            text += std::format(" {} file(s) from the scrape", published);
        if (plan.composedToCopy != 0)
            text += std::format("{} {} mix picture(s) composed by the export", published != 0 ? "," : "", plan.composedToCopy);
        report.lines.push_back(std::move(text));
    }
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
    const std::string toWrite = ExportRunPlan::SizeText(plan.bytesToCopy, plan.bytesEstimated != 0);
    report.lines.push_back(std::format("To write: {}{}", toWrite, freeBytes ? std::format(", free at the destination: {}", BrowserFormat::Size(*freeBytes)) : std::string()));
    if (freeBytes && *freeBytes < plan.bytesToCopy)
    {
        report.doesNotFit = true;
        report.lines.push_back(std::format("WARNING: the files to write ({}) do not fit in the free space ({})", toWrite, BrowserFormat::Size(*freeBytes)));
    }
    if (plan.removed != 0)
        report.lines.push_back(std::format("{} file(s) written by an earlier export are no longer wanted and will be removed ({})", plan.removed, BrowserFormat::Size(plan.bytesToRemove)));
    if (report.nothingToDo)
        report.lines.push_back("Nothing to do: the destination is up to date.");

    for (const ExportGameListWork& work : plan.gameLists)
    {
        if (work.action != ExportAction::Add && work.action != ExportAction::Replace)
            continue;
        ExportPlanRow row;
        row.action = work.action == ExportAction::Add ? ExportPlanRowAction::Add : ExportPlanRowAction::Replace;
        row.kind = RoleName(ExportFileRole::GameList);
        row.system = work.system;
        row.path = work.path;
        row.size = work.text.size();
        row.hasSize = true;
        row.detail = std::format("entries: {} added, {} updated, {} removed{}", work.entriesAdded, work.entriesUpdated, work.entriesRemoved,
                                 work.backupPath.empty() ? std::string() : "; the list that is there is kept as " + ExportPathRules::FileName(work.backupPath));
        report.rows.push_back(std::move(row));
    }
    for (const ExportProblem& problem : plan.problems)
    {
        report.hasSeriousProblems = report.hasSeriousProblems || IsSerious(problem);
        // A file in the way is a row of its own (made from the plan's item, which knows its game).
        if (problem.kind == ExportProblemKind::Conflict)
            continue;
        ExportPlanRow row;
        row.action = problem.kind == ExportProblemKind::Note ? ExportPlanRowAction::Note : ExportPlanRowAction::Problem;
        row.kind = KindName(problem.kind);
        row.system = SystemOrPath(problem.system, problem.path);
        row.game = problem.game;
        row.path = problem.path;
        row.detail = problem.message;
        report.rows.push_back(std::move(row));
    }
    if (adds.size() > MaxListedAdds)
    {
        report.addsSummarized = true;
        for (ExportPlanRow& total : SummarizeAdds(adds))
            report.rows.push_back(std::move(total));
    }
    else
    {
        for (ExportPlanRow& add : adds)
            report.rows.push_back(std::move(add));
    }
    std::ranges::stable_sort(report.rows, RowOrder{});
    for (const ExportPlanRow& row : report.rows)
    {
        switch (row.action)
        {
        case ExportPlanRowAction::Remove:
            report.removeCount += row.count;
            break;
        case ExportPlanRowAction::Replace:
            report.replaceCount += row.count;
            break;
        case ExportPlanRowAction::Conflict:
            report.conflictCount += row.count;
            break;
        case ExportPlanRowAction::Problem:
            report.problemCount += row.count;
            break;
        case ExportPlanRowAction::Add:
            report.addCount += row.count;
            break;
        case ExportPlanRowAction::Note:
            report.noteCount += row.count;
            break;
        case ExportPlanRowAction::Keep:
            break;
        }
    }
    // Too many removals, replacements, files in the way and problems: the first ones are shown (they are first in the order).
    std::size_t changes = report.removeCount + report.replaceCount + report.conflictCount + report.problemCount;
    if (changes > changeLimit)
    {
        std::vector<ExportPlanRow> shown;
        shown.reserve(report.rows.size());
        std::size_t listed = 0;
        for (ExportPlanRow& row : report.rows)
        {
            const bool change = row.action == ExportPlanRowAction::Remove || row.action == ExportPlanRowAction::Replace || row.action == ExportPlanRowAction::Conflict ||
                                row.action == ExportPlanRowAction::Problem;
            if (change && ++listed > changeLimit)
                report.hiddenRows.push_back(std::move(row));
            else
                shown.push_back(std::move(row));
        }
        report.rows = std::move(shown);
    }
    return report;
}

} // namespace RetroManager
