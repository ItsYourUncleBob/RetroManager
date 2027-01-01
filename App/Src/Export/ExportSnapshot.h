#pragma once

#include <filesystem>
#include <vector>

#include "Export/ExportDestinationSettings.h"
#include "Export/ExportKnownGame.h"
#include "Export/ExportMode.h"
#include "Export/ExportProblem.h"
#include "Export/ExportSystemSnapshot.h"
#include "Import/ImportSourceInfo.h"

namespace RetroManager
{

// What an export needs from the project, taken on the main thread. Plain values only: workers read it, nobody writes it.
struct ExportSnapshot
{
    ExportMode mode = ExportMode::Everything;
    ExportDestinationSettings destination;
    std::filesystem::path projectFolder;
    // The sources of Games Config in priority order (the same records the import reads).
    std::vector<ImportSourceInfo> sources;
    // The MameListXmlPath of the Games Config, resolved against the project folder; empty when none is set.
    std::filesystem::path mameListXml;
    // The FbneoListPath of the Games Config, resolved likewise.
    std::filesystem::path fbneoList;
    // The included systems that have an included game, in the order of the project.
    std::vector<ExportSystemSnapshot> systems;
    // The games that are not exported, for naming the files of an earlier export (see ExportKnownGame).
    std::vector<ExportKnownGame> notExported;
    // What the snapshot found while it worked out what the games publish (two slots with one tag, a name that cannot be used, a recorded file
    // that is not on disk); the plan carries them with the others.
    std::vector<ExportProblem> problems;
};

} // namespace RetroManager
