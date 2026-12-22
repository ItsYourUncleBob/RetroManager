#pragma once

#include "Data/Games/RetroIncludedGamesCache.h"
#include "Data/RetroDataBase.h"

namespace RetroManager
{

// The games side of a project: where the games come from (GamesConfig) and the systems with their games (RetroSystems).
class GamesData : public GDItem
{
    GD_CLASS(GamesData, GDItem)
    GD_CLASS_FIXED
    GD_CLASS_ICON("category")
    GD_ALLOWED_CHILDREN(GamesConfig, RetroSystems)

public:
    GamesData();
    ~GamesData() override;
    // The item is named "Games" (not the class name) in a new project.
    void OnCreated() override;

    // The games over the included systems that are included themselves (what an export would take). Counts every game; GamesData::TreeCell
    // uses the cached number instead (RetroIncludedGamesCache).
    std::int32_t CountIncludedGames() const;

    // For code that wrote IsIncluded of an item of this project through the typed setter (which no signal announces): forgets the cached total.
    void InvalidateIncludedCounts() const { m_includedGames.Invalidate(); }

    // The "games" column shows the cached count of included games; the container is never dimmed or inactive.
    ::GenericData::GDTreeCell TreeCell(std::string_view columnId) const override;

private:
    mutable RetroIncludedGamesCache m_includedGames;
};

} // namespace RetroManager
