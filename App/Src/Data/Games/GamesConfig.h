#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// Where the games come from: an ordered list of sources (was BatoceraConfig). The order of the children is their priority.
class GamesConfig : public GDItem
{
    GD_CLASS(GamesConfig, GDItem)
    GD_CLASS_FIXED
    GD_CLASS_DISPLAY_NAME("Games Config")
    GD_CLASS_ICON("settings")
    GD_ALLOWED_CHILDREN(RetroImageSource, RetroFolderSource)

public:
    GamesConfig();
    ~GamesConfig() override;
};

} // namespace RetroManager
