#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// Where the games come from: an ordered list of sources (was BatoceraConfig). The order of the children is their priority.
class GamesConfig : public GDItem
{
    GD_CLASS(GamesConfig, GDItem)
    GD_CLASS_FIXED
    GD_CLASS_ICON("settings")
    GD_ALLOWED_CHILDREN(RetroImageSource, RetroFolderSource)

public:
    GamesConfig();
    ~GamesConfig() override;
    // The item is named "Games Config" (not the class name) in a new project.
    void OnCreated() override;
};

} // namespace RetroManager
