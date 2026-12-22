#pragma once

#include <filesystem>
#include <memory>

#include "Sources/ContentSource.h"
#include "Sources/ImageFile.h"

namespace RetroManager
{

// A file on the local disk, opened read-only (from the old LocalDiskFileContentSource). Reads are serialised by the ImageFile
// inside; for parallel reads open the file once per thread.
class LocalFileContentSource : public ContentSource
{
public:
    static std::expected<std::unique_ptr<LocalFileContentSource>, GenericData::Error> Open(const std::filesystem::path& path);

    std::uint64_t Size() const override { return m_file->Size(); }
    std::expected<std::size_t, GenericData::Error> Read(std::uint64_t offset, std::span<std::byte> out) const override;

private:
    explicit LocalFileContentSource(std::unique_ptr<ImageFile> file) : m_file(std::move(file)) {}

    std::unique_ptr<ImageFile> m_file;
};

} // namespace RetroManager
