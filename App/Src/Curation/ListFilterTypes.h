#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "UniqueId.h"

namespace RetroManager
{

// What to filter: one system, by one list file.
struct ListFilterRequest
{
    // The RetroSystem item.
    GenericData::UniqueId system;
    // The list file (ListFileReader).
    std::filesystem::path listFile;
};

// A list entry that matched a game, for the result dialog.
struct ListFilterMatch
{
    // The line of the list file.
    std::string listTitle;
    // The game it was assigned to (its name).
    std::string gameName;
    float score = 0.0f;
    // Matched by a LaunchBox id (the score is then 1).
    bool byLaunchBox = false;
    // The rank the game got (0 is the first line of the list).
    int rank = 0;
};

// What Filter By List File did.
struct ListFilterResult
{
    bool cancelled = false;
    bool failed = false;
    std::string error;

    std::string systemName;
    std::string listFileName;
    std::string encoding;
    // The list: entries used, lines that repeat an earlier entry, comment lines.
    std::size_t listEntries = 0;
    std::size_t duplicateLines = 0;
    std::size_t commentLines = 0;
    // The games of the system, and what the filter left of them: included, excluded, and of the excluded the ones that matched an entry but
    // came after the limit.
    std::size_t gamesLooked = 0;
    std::size_t included = 0;
    std::size_t excluded = 0;
    std::size_t cutByLimit = 0;
    // Games of sources with NewGamesNotIncluded: the filter did not look at them (they are not in gamesLooked).
    std::size_t leftAlone = 0;
    // MaxGamesToKeep of the system (0: no limit).
    std::size_t maxGamesToKeep = 0;
    // Entries that matched a game, by LaunchBox id and by title; entries with no game.
    std::size_t matched = 0;
    std::size_t matchedByLaunchBox = 0;
    std::size_t matchedByTitle = 0;
    // The list titles (as written) that no game matched, in list order.
    std::vector<std::string> unmatched;
    // The matches by title that scored below GameTitleMatcher::LowConfidenceBelow, in list order.
    std::vector<ListFilterMatch> lowConfidence;
    // LaunchBox ids were used: the index has this many games (0 when LaunchBox data was not used), and why not otherwise.
    bool launchBoxUsed = false;
    std::size_t launchBoxGames = 0;
    std::string launchBoxNote;
    // Games whose IsIncluded or OurRanking changed; changes not applied because the project changed meanwhile.
    std::size_t gamesChanged = 0;
    std::size_t skipped = 0;
    std::vector<std::string> notes;

    double indexSeconds = 0.0;
    double planSeconds = 0.0;
    double applySeconds = 0.0;

    // The counts in a sentence and the unmatched and low-confidence entries after it, for the output log.
    [[nodiscard]] std::string SummaryText() const;
    // True when the project was changed.
    [[nodiscard]] bool ChangedProject() const { return gamesChanged != 0; }
};

} // namespace RetroManager
