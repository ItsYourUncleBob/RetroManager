#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

#include "Error.h"

namespace RetroManager
{

// One file opened for reading, whatever holds it: random access without loading the file into memory (from the old ContentSource,
// without cloning and without the writing variants). FileSource::OpenFile makes them.
//
// Threads: Read is const and may be called from several threads at once on one object. The file system or image the object was made
// from must outlive it.
class ContentSource
{
public:
    virtual ~ContentSource() = default;

    virtual std::uint64_t Size() const = 0;

    // Fills as much of `out` as the file has from `offset` and returns the number of bytes: fewer than out.size() only at the end of
    // the file, 0 at or past it. A failing disk or damaged image is an Error.
    virtual std::expected<std::size_t, GenericData::Error> Read(std::uint64_t offset, std::span<std::byte> out) const = 0;
};

} // namespace RetroManager
