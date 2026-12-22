#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// The container of the project's destinations: the places games are exported to.
class Destinations : public GDItem
{
    GD_CLASS(Destinations, GDItem)
    GD_CLASS_FIXED
    GD_CLASS_ICON("folder_open")
    GD_ALLOWED_CHILDREN(Destination)

public:
    Destinations();
    ~Destinations() override;
    // The item is named "Destinations" (not the class name) in a new project.
    void OnCreated() override;
};

} // namespace RetroManager
