#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <vector>

#include "Error.h"
#include "Sources/ImageFile.h"

namespace RetroManager
{

// A byte range of an ImageFile, usually one partition: reads are relative to the start of the range and checked against its length.
// A small value; it does not own the file, which must outlive it. Read is const and as thread-safe as ImageFile::Read.
class ImageRegion
{
public:
    ImageRegion() = default;
    ImageRegion(const ImageFile& file, std::uint64_t base, std::uint64_t length) : m_file(&file), m_base(base), m_length(length) {}

    std::uint64_t Base() const { return m_base; }
    std::uint64_t Length() const { return m_length; }
    const ImageFile& File() const { return *m_file; }

    // Fills `out` from `offset` in the region. `what` names what is being read ("ext4 superblock"); a read outside the region or the
    // file is an Error that starts with it.
    std::expected<void, GenericData::Error> Read(std::uint64_t offset, std::span<std::byte> out, std::string_view what) const;

    // The same into a new vector.
    std::expected<std::vector<std::byte>, GenericData::Error> Read(std::uint64_t offset, std::uint64_t length, std::string_view what) const;

private:
    const ImageFile* m_file = nullptr;
    std::uint64_t m_base = 0;
    std::uint64_t m_length = 0;
};

} // namespace RetroManager
