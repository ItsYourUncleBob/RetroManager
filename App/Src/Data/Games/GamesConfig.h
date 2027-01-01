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

    // --- Identification: where Identify Games looks for DAT files (nothing is bundled; nothing is downloaded) ---
    GD_PROPERTY_LIST(std::string, DatPaths)
    GD_ATTR_GROUP(DatPaths, "Identification")
    GD_ATTR_TOOLTIP(DatPaths, "DAT files (No-Intro, Redump, MAME style .dat or .xml) or folders of them, searched below the folder too. Identify Games reads them to name the games by their hashes. They win over the libretro database")
    GD_PROPERTY(std::string, LibretroDatabasePath, "")
    GD_ATTR_WIDGET(LibretroDatabasePath, "Folder")
    GD_ATTR_GROUP(LibretroDatabasePath, "Identification")
    GD_ATTR_TOOLTIP(LibretroDatabasePath, "The folder of a libretro-database checkout or download: its .dat files (metadat and dat) are read by Identify Games")

    // --- Export: the arcade dependency sets (parent, BIOS and device sets of an arcade game) ---
    GD_PROPERTY(std::string, MameListXmlPath, "")
    GD_ATTR_WIDGET(MameListXmlPath, "File")
    GD_ATTR_GROUP(MameListXmlPath, "Export")
    GD_ATTR_TOOLTIP(MameListXmlPath, "The output of 'mame -listxml' (a file of 250 MB or more) from the MAME version on the device. Export reads it to find the parent, BIOS and device sets of every arcade game it exports. Without it, arcade games are exported without those sets")
    GD_PROPERTY(std::string, FbneoListPath, "")
    GD_ATTR_WIDGET(FbneoListPath, "File")
    GD_ATTR_GROUP(FbneoListPath, "Export")
    GD_ATTR_TOOLTIP(FbneoListPath, "FBNeo's arcade list, the XML DAT that comes with FBNeo. The parent and BIOS sets of fbneo and neogeo games are looked up in it first, then in the MAME list (it knows hacks and other sets that MAME does not)")

public:
    GamesConfig();
    ~GamesConfig() override;
    // The item is named "Games Config" (not the class name) in a new project.
    void OnCreated() override;
};

} // namespace RetroManager
