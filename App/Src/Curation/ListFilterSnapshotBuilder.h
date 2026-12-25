#pragma once

#include <expected>

#include "Curation/ListFilterSnapshot.h"
#include "Curation/ListFilterTypes.h"
#include "Error.h"
#include "GDDocument.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Takes the snapshot of Filter By List File on the main thread.
class ListFilterSnapshotBuilder
{
public:
    ListFilterSnapshotBuilder() = delete;

    // An Error when the system is not in the project.
    [[nodiscard]] static std::expected<ListFilterSnapshot, GenericData::Error> Build(const GenericData::GDDocument& document, const ListFilterRequest& request,
                                                                                   const RetroSystemTable& table);
};

} // namespace RetroManager
