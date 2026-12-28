#pragma once

#include <memory>
#include <string>

#include "Export/ExportOrigin.h"
#include "Imaging/MixPlan.h"

namespace RetroManager
{

// A file a game publishes under a tag (its scraped picture of a slot with an output tag), taken from the project when the snapshot is made.
// The file may have vanished since: the gatherer looks at it on the worker.
struct ExportPublishedMedia
{
    // The gamelist.xml tag and the folder below `media`.
    std::string tag;
    // The slot's name, for messages.
    std::string slot;
    // Absolute, UTF-8. Empty for a Composed picture.
    std::string file;
    // CacheFile, PlaceFile or Composed, and the identity (see ExportOrigin).
    ExportOriginKind kind = ExportOriginKind::PlaceFile;
    std::string identity;
    // Composed only: the plan of the picture (a copy made on the main thread: the active level only, no pointer into the model), composed by
    // the export on a worker. The identity is the MixTag of the plan.
    std::shared_ptr<const MixPlan> plan;
};

} // namespace RetroManager
