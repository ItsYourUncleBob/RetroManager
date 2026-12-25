#pragma once

#include <atomic>

#include "Curation/ListFile.h"
#include "Curation/ListFilterPlan.h"
#include "Curation/ListFilterSnapshot.h"
#include "GameNames/LaunchBoxNameIndex.h"

namespace RetroManager
{

// Works out which games of a system the list keeps. UI-free, runs on a worker (the snapshot is plain values).
//
// The rules, ported from the old tool (Docs/Design/Curation.md):
//  1. Every list entry gets a title key (its ':' separated titles, plus the names LaunchBox holds for the games they name) and every game a
//     key (its name, its ROM file name, its identified name, plus the LaunchBox names).
//  2. An entry and a game that name the same LaunchBox game match with score 1; otherwise GameTitleMatcher::Score must reach 0.72.
//  3. The pairs are taken best score first (one game per entry and one entry per game): ties go to the entry earlier in the list, then to the
//     ROM of the preferred region (the project's RegionPriority), then to a ROM that is not a beta, prototype or demo, then to the game that
//     comes first in the system.
//  4. The entries that got a game are ranked 0, 1, 2 in list order. A game is included when it has a rank, and the system's MaxGamesToKeep is
//     0 or larger than the rank; every other game is excluded. OurRanking is the rank (-1 for a game with none).
class ListFilterPlanner
{
public:
    ListFilterPlanner() = delete;

    // `index` may be null (title scores only). `cancel` may be null.
    [[nodiscard]] static ListFilterPlan Plan(const ListFilterSnapshot& snapshot, const ListFile& list, const LaunchBoxNameIndex* index, const std::atomic<bool>* cancel);
};

} // namespace RetroManager
