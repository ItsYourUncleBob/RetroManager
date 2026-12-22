#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// The games side of a project: where the games come from (GamesConfig) and the systems with their games (RetroSystems).
class GamesData : public GDItem
{
    GD_CLASS(GamesData, GDItem)
    GD_CLASS_FIXED
    GD_CLASS_DISPLAY_NAME("Games")
    GD_CLASS_ICON("category")
    GD_ALLOWED_CHILDREN(GamesConfig, RetroSystems)

public:
    GamesData();
    ~GamesData() override;
};

} // namespace RetroManager
