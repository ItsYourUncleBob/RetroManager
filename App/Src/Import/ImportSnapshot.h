#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "Import/ImportCommandKind.h"
#include "Import/ImportGameValues.h"
#include "Import/ImportOptions.h"
#include "Import/ImportSourceInfo.h"
#include "Systems/RetroSystemInfo.h"
#include "UniqueId.h"

namespace RetroManager
{

// A game of the project as the import sees it.
struct ImportGameSnapshot
{
    GenericData::UniqueId id;
    bool isIncluded = false;
    ImportGameValues values;
};

// A system of the project with the games the command works on.
struct ImportSystemSnapshot
{
    GenericData::UniqueId id;
    // The item name of the RetroSystem: the folder name in the sources.
    std::string folderName;
    // The system-table id (the system's System, else the folder name).
    std::string tableId;
    // The system-table entry (the id is the folder name); empty extensions when the table does not know the system.
    RetroSystemInfo info;
    bool isKnownSystem = false;
    std::vector<ImportGameSnapshot> games;
};

// What an import needs from the project, taken on the main thread. Plain values only: workers read it, nobody writes it.
struct ImportSnapshot
{
    ImportCommandKind kind = ImportCommandKind::ImportData;
    ImportOptions options;
    // The folder of the project file; relative source paths are resolved against it.
    std::filesystem::path projectFolder;
    // MameListXmlPath of the Games Config, resolved against the project folder; empty when none is set.
    std::filesystem::path mameListXml;
    // FbneoListPath of the Games Config, resolved likewise.
    std::filesystem::path fbneoList;
    // The sources in priority order.
    std::vector<ImportSourceInfo> sources;
    std::vector<ImportSystemSnapshot> systems;
    // Set for UpdateMetadata of selected games: only these games are updated, whatever their inclusion.
    bool onlySelectedGames = false;
};

} // namespace RetroManager
