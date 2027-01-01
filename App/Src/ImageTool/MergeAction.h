#pragma once

namespace RetroManager
{

// What merge-plan says about one game; only rows that say Add are copied by merge-apply. The order is that of the summaries.
enum class MergeAction
{
    Add,
    Present,
    PossibleDuplicate,
    NotAGame,
    Review,
};

} // namespace RetroManager
