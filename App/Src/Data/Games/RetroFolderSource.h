#pragma once

#include "Data/Games/RetroFilesSource.h"

namespace RetroManager
{

// A source that is a folder: the share folder of a device, or a plain folder of ROMs (was BatoceraShareRef). A folder with a
// gamelist.xml per system is read from it, otherwise the ROMs are scanned.
class RetroFolderSource : public RetroFilesSource
{
    GD_CLASS(RetroFolderSource, RetroFilesSource)
    GD_CLASS_DISPLAY_NAME("Folder Source")
    GD_CLASS_ICON("folder_open")

    GD_PROPERTY(std::string, FolderPath, "")
    GD_ATTR_WIDGET(FolderPath, "Folder")
    GD_ATTR_GROUP(FolderPath, "Source")
    GD_ATTR_TOOLTIP(FolderPath, "The folder to read: a device share folder (it contains roms and bios) or a folder of ROMs")

public:
    RetroFolderSource();
    ~RetroFolderSource() override;
};

} // namespace RetroManager
