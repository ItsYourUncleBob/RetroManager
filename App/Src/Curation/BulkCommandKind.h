#pragma once

namespace RetroManager
{

// The bulk curation commands (BulkPlanner): each changes many games of the selected systems in one undo step.
enum class BulkCommandKind
{
    IncludeAll,
    ExcludeAll,
    ExcludeLowRated,
    OrderAlphabetically,
    OrderByRanking,
    ClearFavorites,
    CopyFavorites,
    ClearKidGames,
    CopyKidGames
};

} // namespace RetroManager
