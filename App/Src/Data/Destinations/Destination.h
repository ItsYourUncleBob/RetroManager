#pragma once

#include "Data/RetroEnums.h"
#include "Data/RetroDataBase.h"

namespace RetroManager
{

// A place games are exported to (plan 5.4). Batocera, Knulli, RetroBat and Recalbox all take the same layout
// (<root>/roms/<system>/ with gamelist.xml and media/<tag>/, and <root>/bios/); Kind only supplies defaults and labels.
class Destination : public GDItem
{
    GD_CLASS(Destination, GDItem)
    GD_CLASS_DISPLAY_NAME("Destination")
    GD_CLASS_ICON("open_in_new")
    GD_IS_LEAF

    GD_PROPERTY(DestinationKind, Kind, DestinationKind::LocalFolder)
    GD_ATTR_GROUP(Kind, "Destination")
    GD_ATTR_TOOLTIP(Kind, "What kind of device or folder this is; supplies defaults and labels only, the output layout is the same for all kinds")
    GD_PROPERTY(std::string, RootPath, "")
    GD_ATTR_WIDGET(RootPath, "Folder")
    GD_ATTR_GROUP(RootPath, "Destination")
    GD_ATTR_TOOLTIP(RootPath, "The folder that contains roms and bios (for example a mapped device share); for RetroBat its install folder")
    GD_PROPERTY(bool, ExportRoms, true)
    GD_ATTR_GROUP(ExportRoms, "Export")
    GD_ATTR_TOOLTIP(ExportRoms, "Export ROM files and gamelists to this destination")
    GD_PROPERTY(bool, ExportBios, true)
    GD_ATTR_GROUP(ExportBios, "Export")
    GD_ATTR_TOOLTIP(ExportBios, "Export BIOS files to this destination")
    GD_PROPERTY(bool, ExportMedia, true)
    GD_ATTR_GROUP(ExportMedia, "Export")
    GD_ATTR_TOOLTIP(ExportMedia, "Export media (images, videos, manuals) to this destination")
    GD_PROPERTY(bool, KeepDeviceState, true)
    GD_ATTR_GROUP(KeepDeviceState, "Export")
    GD_ATTR_TOOLTIP(KeepDeviceState, "Keep the play count, last played, game time, hidden, favourite and kid-game values found in the destination's gamelist. The project's Make Favorite and Make Kid Game are applied only to games new to the destination; where the two differ on an existing game the device value stays.")
    GD_PROPERTY(std::string, LastExport, "")
    GD_ATTR_READONLY(LastExport)
    GD_ATTR_GROUP(LastExport, "Export")
    GD_ATTR_TOOLTIP(LastExport, "When this destination was last exported to, and a summary of what was written")

public:
    Destination();
    ~Destination() override;
};

} // namespace RetroManager
