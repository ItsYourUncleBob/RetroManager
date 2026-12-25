#pragma once

#include <expected>

#include "Error.h"
#include "GDDocument.h"
#include "Identify/IdentifyTypes.h"
#include "Identify/IdentifySnapshot.h"
#include "Identify/IdentifyWanted.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Takes the snapshot of a project for Identify Games (main thread). The games of the wanted systems: an arcade system's games are
// looked up by their file's set name, the others by their hashes (IdentifyGameKeys). Plain copies of the values only: the snapshot is
// taken on the main thread and has to be quick.
class IdentifySnapshotBuilder
{
public:
    IdentifySnapshotBuilder() = delete;

    // An Error when the project has no systems or a wanted system is not in it.
    [[nodiscard]] static std::expected<IdentifySnapshot, GenericData::Error> Build(const GenericData::GDDocument& document, const IdentifyRequest& request,
                                                                                    const RetroSystemTable& table);
    // The keys to keep from the DAT files for these games (a worker does this: it normalises a hash per game).
    [[nodiscard]] static IdentifyWanted WantedOf(const IdentifySnapshot& snapshot);
};

} // namespace RetroManager
