#include "Import/ImportResult.h"

#include <format>

namespace RetroManager
{

void ImportResult::TakePlan(const ImportPlan& plan)
{
    plannedCreates = plan.creates.size();
    plannedUpdates = plan.updates.size();
    plannedExcludes = plan.excludes.size();
    matched = plan.matched;
    relinked = plan.relinked;
    skippedEntries = plan.skippedEntries;
    lowerPriorityEntries = plan.lowerPriorityEntries;
    idsSet = plan.idsSet;
    idsUnmatched = plan.idsUnmatched;
    gamesLooked = plan.gamesLooked;
    notes = plan.notes;
    problems = plan.problems;
}

std::string ImportResult::SummaryText() const
{
    std::string text;
    const std::string name(ImportCommandName(kind));
    if (failed)
        return std::format("{}: failed: {}", name, error);
    if (cancelled)
        return std::format("{}: cancelled; the project was not changed", name);
    switch (kind)
    {
    case ImportCommandKind::ImportData:
        text = std::format("{}: added {} game(s), updated {} existing game(s) ({} properties), relinked {} ROM path(s), excluded {} game(s) not present in any ROM source", name,
                           applied.created, applied.updated, applied.propertiesChanged, relinked, applied.excluded);
        break;
    case ImportCommandKind::ImportNewGames: text = std::format("{}: added {} new game(s); {} entries already in the project", name, applied.created, matched); break;
    case ImportCommandKind::PruneMissingGames: text = std::format("{}: excluded {} game(s)", name, applied.excluded); break;
    case ImportCommandKind::UpdateMetadata:
        text = std::format("{}: looked at {} game(s), changed {} ({} properties)", name, gamesLooked, applied.updated, applied.propertiesChanged);
        break;
    case ImportCommandKind::ImportGameIds:
        text = std::format("{}: set the game id of {} game(s); {} ids in the lists matched no game", name, applied.updated, idsUnmatched);
        break;
    }
    if (skippedEntries != 0)
        text += std::format("; {} entries skipped by the rules (no description, listed BIOS sets, no ROM path)", skippedEntries);
    if (lowerPriorityEntries != 0)
        text += std::format("; {} entries left out because a source with a higher priority supplied the game", lowerPriorityEntries);
    if (applied.skipped != 0)
        text += std::format("; {} change(s) not applied because the project changed meanwhile", applied.skipped);
    if (!problems.empty())
        text += std::format("; {} problem(s)", problems.size());
    for (const std::string& note : notes)
        text += "\n  " + note;
    for (const ImportProblem& problem : problems)
        text += "\n  problem: " + problem.Text();
    for (const std::string& note : applied.notes)
        text += "\n  skipped: " + note;
    return text;
}

} // namespace RetroManager
