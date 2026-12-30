#pragma once

#include <filesystem>
#include <string>

namespace RetroManager
{

// What the user chose for an import of a project of the old tools.
struct LegacyImportRequest
{
    // The `.batoceraproj` (required) and the `.scraperproj` (optional, empty for none). Both are only read.
    std::filesystem::path batoceraFile;
    std::filesystem::path scraperFile;
    // The folder of the new project (it does not exist yet, or is empty) and the name of the project, which is also the stem of the `.rmproj` file.
    std::filesystem::path projectFolder;
    std::string projectName;
};

} // namespace RetroManager
