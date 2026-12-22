#pragma once

#include <expected>
#include <filesystem>
#include <vector>

#include "Error.h"
#include "GDDocument.h"
#include "Import/ImportRequest.h"
#include "Import/ImportSnapshot.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Takes the snapshot of the project that an import works from. Main thread. Nothing is changed.
class ImportSnapshotBuilder
{
public:
    ImportSnapshotBuilder() = delete;

    // The sources of the project (GamesConfig children) and the systems and games the request names. A project without GamesData or
    // GamesConfig is an Error. A system that does not exist is an Error naming its id.
    [[nodiscard]] static std::expected<ImportSnapshot, GenericData::Error> Build(const GenericData::GDDocument& document, const ImportRequest& request,
                                                                                 const RetroSystemTable& table);

    // The sources of the project in priority order (empty when there is no GamesConfig). Relative paths are resolved against the project folder.
    [[nodiscard]] static std::vector<ImportSourceInfo> SourcesOf(const GenericData::GDDocument& document);

    // A source for a plain folder (use for ROMs and metadata), for Import Game IDs Only and tests.
    [[nodiscard]] static ImportSourceInfo FolderSource(const std::filesystem::path& folder, std::string name = {});
};

} // namespace RetroManager
