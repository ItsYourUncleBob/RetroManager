#pragma once

#include <expected>

#include "Error.h"
#include "Export/ExportRequest.h"
#include "Export/ExportSnapshot.h"
#include "GDDocument.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Takes the snapshot of the project that an export works from. Main thread. Nothing is changed.
class ExportSnapshotBuilder
{
public:
    ExportSnapshotBuilder() = delete;

    // A project without Games or Destinations, a destination that is not in the project or has no root path is an Error.
    [[nodiscard]] static std::expected<ExportSnapshot, GenericData::Error> Build(const GenericData::GDDocument& document, const ExportRequest& request,
                                                                                 const RetroSystemTable& table);
};

} // namespace RetroManager
