#include "Curation/ListFilterTypes.h"

#include <algorithm>
#include <format>

namespace RetroManager
{

std::string ListFilterResult::SummaryText() const
{
    constexpr std::size_t MaxLines = 50;
    if (cancelled)
        return "Filter By List File: cancelled; the project was not changed";
    if (failed)
        return std::format("Filter By List File: failed: {}", error);
    std::string text = std::format("Filter By List File ({}): list '{}' with {} entries: {} of {} games included, {} excluded", systemName, listFileName, listEntries,
                                   included, gamesLooked, excluded);
    if (maxGamesToKeep != 0)
        text += std::format(" (limit MaxGamesToKeep {}: {} matched games cut)", maxGamesToKeep, cutByLimit);
    if (leftAlone != 0)
        text += std::format("; {} {} of sources with NewGamesNotIncluded left alone", leftAlone, leftAlone == 1 ? "game" : "games");
    text += std::format("; {} entries matched ({} by LaunchBox id, {} by title), {} not matched, {} low confidence", matched, matchedByLaunchBox, matchedByTitle,
                        unmatched.size(), lowConfidence.size());
    if (ChangedProject())
        text += std::format("; {} games changed", gamesChanged);
    else
        text += "; nothing to change";
    if (!launchBoxNote.empty())
        text += std::format("\n  LaunchBox: {}", launchBoxNote);
    for (std::size_t i = 0; i < unmatched.size() && i < MaxLines; ++i)
        text += std::format("\n  not matched: {}", unmatched[i]);
    if (unmatched.size() > MaxLines)
        text += std::format("\n  not matched: ... and {} more", unmatched.size() - MaxLines);
    for (std::size_t i = 0; i < lowConfidence.size() && i < MaxLines; ++i)
        text += std::format("\n  low confidence: '{}' -> '{}' ({:.2f})", lowConfidence[i].listTitle, lowConfidence[i].gameName, lowConfidence[i].score);
    if (lowConfidence.size() > MaxLines)
        text += std::format("\n  low confidence: ... and {} more", lowConfidence.size() - MaxLines);
    for (const std::string& note : notes)
        text += std::format("\n  skipped: {}", note);
    return text;
}

} // namespace RetroManager
