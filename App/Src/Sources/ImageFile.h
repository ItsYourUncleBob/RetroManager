#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <span>

#include "Error.h"

namespace RetroManager
{

// A large file (a disk image, a ROM) opened read-only for random-access reads with 64-bit offsets. From the old ImageFile; the old
// partition state (setPartition) and all writing are gone: partition-relative reads use ImageRegion.
//
// Threads: Read is const and may be called from any number of threads at once. The reads of one ImageFile are serialised by a
// mutex (seek and read share one stream), so threads do not read faster than one; a worker that needs its own handle opens the
// file again with Open, which is cheap.
class ImageFile
{
public:
    // Opens the file for reading. The Error names the path.
    static std::expected<std::unique_ptr<ImageFile>, GenericData::Error> Open(const std::filesystem::path& path);

    const std::filesystem::path& Path() const { return m_path; }
    // The size of the file when it was opened.
    std::uint64_t Size() const { return m_size; }

    // Fills `out` from absolute `offset`. A read that is not entirely inside the file is an Error (nothing is returned for a short
    // read) naming the offset and length.
    std::expected<void, GenericData::Error> Read(std::uint64_t offset, std::span<std::byte> out) const;

private:
    ImageFile() = default;

    std::filesystem::path m_path;
    std::uint64_t m_size = 0;
    mutable std::mutex m_mutex;
    mutable std::ifstream m_stream;
};

} // namespace RetroManager
