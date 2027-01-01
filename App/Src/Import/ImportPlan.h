#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Import/GameFileTally.h"
#include "Import/ImportCommandKind.h"
#include "Import/ImportGameValues.h"
#include "Import/ImportProblem.h"
#include "Import/ImportReadData.h"

namespace RetroManager
{

// One property of a game that the plan changes, as text for the log and the preview.
struct ImportPropertyChange
{
    std::string property;
    std::string oldText;
    std::string newText;
};

// A game to add to a system.
struct ImportGameCreate
{
    std::size_t systemIndex = 0;
    ImportGameValues values;
    // Why: which source listed it and why nothing in the project matched.
    std::string reason;
    // False for a game of a source with NewGamesNotIncluded.
    bool isIncluded = true;
};

// An existing game that changes.
struct ImportGameUpdate
{
    std::size_t systemIndex = 0;
    GenericData::UniqueId gameId;
    // What the snapshot held and what the game becomes. `changes` names the properties that differ.
    ImportGameValues oldValues;
    ImportGameValues newValues;
    std::vector<ImportPropertyChange> changes;
    std::string reason;
};

// An included game that becomes excluded (IsIncluded false). Games are never removed.
struct ImportGameExclude
{
    std::size_t systemIndex = 0;
    GenericData::UniqueId gameId;
    std::string gameName;
    std::string romPath;
    std::string reason;
};

// What an import will do, decided from a snapshot and what was read; a plain value. Nothing has been written yet.
struct ImportPlan
{
    ImportCommandKind kind = ImportCommandKind::ImportData;
    std::vector<ImportGameCreate> creates;
    std::vector<ImportGameUpdate> updates;
    std::vector<ImportGameExclude> excludes;
    // Games found in a source that already were in the project (refreshed or left alone); entries skipped by a rule; entries left out
    // because a source with a higher priority supplied the game.
    std::size_t matched = 0;
    std::size_t relinked = 0;
    std::size_t skippedEntries = 0;
    std::size_t lowerPriorityEntries = 0;
    // Additional files that were not imported, and games imported as unsure, one tally per reason (GameFileClassifier).
    std::vector<GameFileTally> fileTallies;
    // Import Game IDs: the ids set, and entries with an id that no game has.
    std::size_t idsSet = 0;
    std::size_t idsUnmatched = 0;
    // Games the Update Metadata command looked at.
    std::size_t gamesLooked = 0;
    // Games that Import Data could not find in a source and that may have moved: the caller looks for them (ImportReader::FindRelinks)
    // and plans again with the answers. [system index] -> queries. Empty when the plan is complete.
    std::vector<std::vector<ImportRelinkQuery>> relinkQueries;
    // Notes of what was left out and why (a system no source has, a skipped rule).
    std::vector<std::string> notes;
    std::vector<ImportProblem> problems;

    [[nodiscard]] bool IsEmpty() const { return creates.empty() && updates.empty() && excludes.empty(); }
    [[nodiscard]] bool NeedsRelinkAnswers() const
    {
        for (const auto& queries : relinkQueries)
        {
            if (!queries.empty())
                return true;
        }
        return false;
    }
};

} // namespace RetroManager
