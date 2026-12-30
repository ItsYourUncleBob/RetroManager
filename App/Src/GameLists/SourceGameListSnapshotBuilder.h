#pragma once

#include <expected>

#include "Error.h"
#include "GDDocument.h"
#include "GameLists/SourceGameListSnapshot.h"
#include "UniqueId.h"

namespace RetroManager
{

// Takes the snapshot Write Gamelist To Source works from. Main thread. Nothing is changed.
class SourceGameListSnapshotBuilder
{
public:
    SourceGameListSnapshotBuilder() = delete;

    // The folder source `source`, or every folder source of the project when `source` is the null id. A disk-image source (named or not) is
    // never written: naming one is an Error that says so. A project without a folder source, or whose folder sources hold no game of an
    // included system, is an Error too.
    [[nodiscard]] static std::expected<SourceGameListSnapshot, GenericData::Error> Build(const GenericData::GDDocument& document, const GenericData::UniqueId& source);

    // The text that says why a source cannot be written, or an empty string when it can (a folder source).
    [[nodiscard]] static std::string WhyNotWritable(const GenericData::GDDocument& document, const GenericData::UniqueId& source);
};

} // namespace RetroManager
