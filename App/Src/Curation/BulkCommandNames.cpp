#include "Curation/BulkCommandNames.h"

namespace RetroManager
{

std::string_view BulkCommandNames::Id(BulkCommandKind kind)
{
    switch (kind)
    {
    case BulkCommandKind::IncludeAll:
        return "Retro.IncludeAll";
    case BulkCommandKind::ExcludeAll:
        return "Retro.ExcludeAll";
    case BulkCommandKind::ExcludeLowRated:
        return "Retro.ExcludeLowRated";
    case BulkCommandKind::OrderAlphabetically:
        return "Retro.OrderAlphabetically";
    case BulkCommandKind::OrderByRanking:
        return "Retro.OrderByRanking";
    case BulkCommandKind::ClearFavorites:
        return "Retro.ClearFavorites";
    case BulkCommandKind::CopyFavorites:
        return "Retro.CopyFavorites";
    case BulkCommandKind::ClearKidGames:
        return "Retro.ClearKidGames";
    case BulkCommandKind::CopyKidGames:
        return "Retro.CopyKidGames";
    }
    return {};
}

std::string_view BulkCommandNames::Label(BulkCommandKind kind)
{
    switch (kind)
    {
    case BulkCommandKind::IncludeAll:
        return "Include All";
    case BulkCommandKind::ExcludeAll:
        return "Exclude All";
    case BulkCommandKind::ExcludeLowRated:
        return "Exclude Low Rated";
    case BulkCommandKind::OrderAlphabetically:
        return "Order Alphabetically";
    case BulkCommandKind::OrderByRanking:
        return "Order By Ranking";
    case BulkCommandKind::ClearFavorites:
        return "Clear Favorites";
    case BulkCommandKind::CopyFavorites:
        return "Copy Favorites";
    case BulkCommandKind::ClearKidGames:
        return "Clear Kid Games";
    case BulkCommandKind::CopyKidGames:
        return "Copy Kid Games";
    }
    return {};
}

std::string_view BulkCommandNames::Description(BulkCommandKind kind)
{
    switch (kind)
    {
    case BulkCommandKind::IncludeAll:
        return "Include every game of the selected systems (or the selected games); the system's own IsIncluded is not changed";
    case BulkCommandKind::ExcludeAll:
        return "Exclude every game of the selected systems (or the selected games); the system's own IsIncluded is not changed";
    case BulkCommandKind::ExcludeLowRated:
        return "Exclude the games rated below the threshold of the Retro Manager options, unless their developer or publisher is in the keep list";
    case BulkCommandKind::OrderAlphabetically:
        return "Put the games of each selected system in alphabetical order (case-insensitive by name)";
    case BulkCommandKind::OrderByRanking:
        return "Put the games of each selected system in the order of OurRanking (best first, unranked last, ties by name)";
    case BulkCommandKind::ClearFavorites:
        return "Clear MakeFavorite on the games of the selected systems (the device's IsFavorite is not changed)";
    case BulkCommandKind::CopyFavorites:
        return "Set MakeFavorite of each game of the selected systems to the device's IsFavorite";
    case BulkCommandKind::ClearKidGames:
        return "Clear MakeKidGame on the games of the selected systems (the device's IsKidGame is not changed)";
    case BulkCommandKind::CopyKidGames:
        return "Set MakeKidGame of each game of the selected systems to the device's IsKidGame";
    }
    return {};
}

bool BulkCommandNames::IsOrdering(BulkCommandKind kind)
{
    return kind == BulkCommandKind::OrderAlphabetically || kind == BulkCommandKind::OrderByRanking;
}

} // namespace RetroManager
