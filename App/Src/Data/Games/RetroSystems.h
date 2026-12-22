#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// The container of the project's systems. A system is in the project when a RetroSystem exists for it.
class RetroSystems : public GDItem
{
    GD_CLASS(RetroSystems, GDItem)
    GD_CLASS_FIXED
    GD_CLASS_DISPLAY_NAME("Systems")
    GD_CLASS_ICON("folder")
    GD_ALLOWED_CHILDREN(RetroSystem)

public:
    RetroSystems();
    ~RetroSystems() override;
};

} // namespace RetroManager
