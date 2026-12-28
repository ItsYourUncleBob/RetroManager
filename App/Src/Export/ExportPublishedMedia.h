#pragma once

#include <string>

#include "Export/ExportOrigin.h"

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
    // Absolute, UTF-8.
    std::string file;
    // CacheFile or PlaceFile, and the identity (see ExportOrigin).
    ExportOriginKind kind = ExportOriginKind::PlaceFile;
    std::string identity;
};

} // namespace RetroManager
