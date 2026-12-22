#pragma once

#include "Data/Games/RetroFilesSource.h"

namespace RetroManager
{

// A source that is a disk image (.img) files are read from directly (was BatoceraImageRef).
class RetroImageSource : public RetroFilesSource
{
    GD_CLASS(RetroImageSource, RetroFilesSource)
    GD_CLASS_DISPLAY_NAME("Image Source")
    GD_CLASS_ICON("file_open")

    GD_PROPERTY(std::string, Filename, "")
    GD_ATTR_WIDGET(Filename, "File,Ext=img")
    GD_ATTR_GROUP(Filename, "Source")
    GD_ATTR_TOOLTIP(Filename, "The disk image (.img) file to read")

public:
    RetroImageSource();
    ~RetroImageSource() override;
};

} // namespace RetroManager
