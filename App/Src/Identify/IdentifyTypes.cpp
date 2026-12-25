#include "Identify/IdentifyTypes.h"

#include <format>

namespace RetroManager
{

std::string IdentifyResult::SummaryText() const
{
    if (failed)
        return "Identify Games: failed: " + error;
    if (cancelled)
        return "Identify Games: cancelled; the project was not changed";
    std::string text = std::format("Identify Games: looked at {} game(s): {} identified, {} unknown to the DAT files, {} without hashes (compute hashes first); renamed {}", gamesLooked,
                                   known, unknown, withoutHashes, renamed);
    text += std::format("\n  read {} of {} DAT file(s), {} entries", filesRead, filesFound, entriesSeen);
    if (filesNotDat != 0)
        text += std::format("; {} file(s) are not DAT files", filesNotDat);
    if (filesUnreadable != 0)
        text += std::format("; {} file(s) could not be read", filesUnreadable);
    if (malformedEntries != 0)
        text += std::format("; {} damaged entries skipped", malformedEntries);
    if (namesKept != 0)
        text += std::format("; {} name(s) kept because they were typed or scraped", namesKept);
    if (duplicateNames != 0)
        text += std::format("; {} game(s) now share a name with another game of their system", duplicateNames);
    if (skipped != 0)
        text += std::format("; {} change(s) not applied because the project changed meanwhile", skipped);
    for (const IdentifySystemSummary& system : systems)
    {
        text += std::format("\n  {}: {} game(s), {} identified, {} unknown, {} without hashes, {} renamed", system.system, system.games, system.known, system.unknown, system.withoutHashes,
                            system.renamed);
    }
    for (const ImportProblem& problem : problems)
        text += "\n  problem: " + problem.Text();
    for (const std::string& note : notes)
        text += "\n  skipped: " + note;
    return text;
}

} // namespace RetroManager
