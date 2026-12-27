#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "GDDocument.h"
#include "Import/ImportSourceInfo.h"
#include "UniqueId.h"

namespace RetroManager
{

// Whether a destination's folder may be exported to, checked before anything is planned. Reads the file system (is it there, is it a
// folder), never writes: the root is never created (a share that is not mounted is a problem to tell the user, not a folder to make).
//
// Refused: no folder set; a folder that does not exist; a path that is not a folder; the project's own folder; a folder inside a folder
// source of the project (an export would write into a source) and a folder that contains one (a source would be inside what the export
// manages). The text of the answer names the destination and the problem.
class ExportDestinationCheck
{
public:
    ExportDestinationCheck() = delete;

    // The problem with the destination `destination` of the project, or nothing when it may be exported to. A destination that is not in
    // the project is a problem too.
    [[nodiscard]] static std::optional<std::string> Problem(const GenericData::GDDocument& document, const GenericData::UniqueId& destination);

    // The same over plain values: `rootPath` as typed (a relative one is resolved against `projectFolder`).
    [[nodiscard]] static std::optional<std::string> Problem(std::string_view destinationName, std::string_view rootPath, const std::filesystem::path& projectFolder,
                                                            const std::vector<ImportSourceInfo>& sources);

    // True when `inner` is `outer` or below it (compared as the file system does on Windows: without regard to case, through links).
    [[nodiscard]] static bool IsSameOrInside(const std::filesystem::path& inner, const std::filesystem::path& outer);
};

} // namespace RetroManager
