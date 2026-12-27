#pragma once

#include <filesystem>
#include <string>

#include "Data/RetroEnums.h"
#include "UniqueId.h"

namespace RetroManager
{

// A Destination of the project as a plain value.
struct ExportDestinationSettings
{
    GenericData::UniqueId id;
    std::string name;
    DestinationKind kind = DestinationKind::LocalFolder;
    // The folder that holds roms and bios (a relative path is resolved against the project folder).
    std::filesystem::path root;
    bool exportRoms = true;
    bool exportBios = true;
    bool exportMedia = true;
    bool keepDeviceState = true;
};

} // namespace RetroManager
