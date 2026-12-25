#pragma once

#include "Curation/BulkPlan.h"
#include "Curation/BulkRequest.h"
#include "GDDocument.h"

namespace RetroManager
{

// Works out what a bulk command changes, from the present state of the document (main thread; one pass over the games in scope, a few
// milliseconds per 50,000 games). Nothing is changed. The rules, ported from the old tool where noted:
//
//   Include All / Exclude All   the games' IsIncluded (the old tool did not touch the system's own IsIncluded either).
//   Exclude Low Rated           a game that is included, has a Rating below BulkOptions::lowRatedBelow and neither developer nor publisher
//                               contains a keep-list word (any case, as a substring) is excluded. A game with Rating 0 is unrated: kept
//                               unless BulkOptions::excludeUnrated (the old tool excluded it, since 0 < 0.4).
//   Order Alphabetically        the games of a system by name, compared case-insensitively (lower-cased Unicode), equal ones by the exact
//                               text; children that are not games keep their places. Order By Ranking: OurRanking ascending, a game with
//                               no ranking (-1) after the ranked ones, ties alphabetically; when no game of the system is ranked nothing
//                               is reordered (as the old tool).
//   Clear Favorites / Kid Games MakeFavorite / MakeKidGame off. Copy: MakeFavorite = IsFavorite and MakeKidGame = IsKidGame for every game
//                               (a game that is not a favourite on the device loses its MakeFavorite, as in the old tool).
class BulkPlanner
{
public:
    BulkPlanner() = delete;

    [[nodiscard]] static BulkPlan Plan(const GenericData::GDDocument& document, const BulkRequest& request);
};

} // namespace RetroManager
