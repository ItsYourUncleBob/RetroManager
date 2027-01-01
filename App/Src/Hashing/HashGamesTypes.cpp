#include "Hashing/HashGamesTypes.h"

#include <format>

namespace RetroManager
{

std::string HashGamesResult::SummaryText() const
{
    if (failed)
        return "Hash Games: failed: " + error;
    if (cancelled)
        return "Hash Games: cancelled; the project was not changed";
    std::string text = std::format("Hash Games: {} game(s) needed hashes; hashed {} file(s), {} found in the ROM index, {} failed; set {} value(s) on {} game(s)", gamesWanted, filesHashed,
                                   filesFromIndex, filesFailed, valuesSet, gamesUpdated);
    if (playlistsSkipped != 0)
        text += std::format("; {} playlist(s) (.m3u) not hashed", playlistsSkipped);
    if (skipped != 0)
        text += std::format("; {} not written because the project changed meanwhile", skipped);
    for (const ImportProblem& problem : problems)
        text += "\n  problem: " + problem.Text();
    return text;
}

} // namespace RetroManager
