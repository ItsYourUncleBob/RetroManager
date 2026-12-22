#pragma once

#include <cstddef>
#include <expected>
#include <span>

#include "Error.h"

namespace RetroManager
{

// Receiver of a streamed file read (FileSource::CopyFileTo). It is called from the reading thread, one block after the other, and
// is never called concurrently for one copy. A sink that fails (disk full, ...) stops the copy by returning its Error.
class ByteSink
{
public:
    virtual ~ByteSink() = default;
    virtual std::expected<void, GenericData::Error> Write(std::span<const std::byte> block) = 0;
};

} // namespace RetroManager
