#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// One system of the collection with its games (was BatoceraSystem). Stored in a file of its own. The item name is the
// system's folder name; System holds the system-table id.
class RetroSystem : public GDItem
{
    GD_CLASS(RetroSystem, GDItem)
    GD_CLASS_DISPLAY_NAME("System")
    GD_CLASS_ICON("system")
    GD_OWN_FILE("Systems/{Name}.retrosystem.json")
    GD_ALLOWED_CHILDREN(RetroGame)

    GD_PROPERTY(std::string, System, "")
    GD_ATTR_GROUP(System, "System")
    GD_ATTR_TOOLTIP(System, "The system-table id of this system (for example snes); never an index")
    GD_ATTR_WIDGET(System, "RetroSystem")
    GD_PROPERTY(bool, IsIncluded, false)
    GD_ATTR_GROUP(IsIncluded, "System")
    GD_ATTR_TOOLTIP(IsIncluded, "Include this system when exporting")
    GD_PROPERTY(std::int32_t, MaxGamesToKeep, 0)
    GD_ATTR_GROUP(MaxGamesToKeep, "System")
    GD_ATTR_TOOLTIP(MaxGamesToKeep, "If not 0, limits the system to this number of games when filtering by a best-games list")

public:
    RetroSystem();
    ~RetroSystem() override;
};

} // namespace RetroManager
