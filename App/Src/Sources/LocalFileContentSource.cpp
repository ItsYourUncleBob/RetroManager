#include "Sources/LocalFileContentSource.h"

#include <algorithm>

namespace RetroManager
{

using GenericData::Error;

std::expected<std::unique_ptr<LocalFileContentSource>, Error> LocalFileContentSource::Open(const std::filesystem::path& path)
{
    std::expected<std::unique_ptr<ImageFile>, Error> file = ImageFile::Open(path);
    if (!file)
        return std::unexpected(file.error());
    return std::unique_ptr<LocalFileContentSource>(new LocalFileContentSource(std::move(*file)));
}

std::expected<std::size_t, Error> LocalFileContentSource::Read(std::uint64_t offset, std::span<std::byte> out) const
{
    if (offset >= m_file->Size())
        return std::size_t{0};
    const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(out.size(), m_file->Size() - offset));
    if (std::expected<void, Error> read = m_file->Read(offset, out.first(count)); !read)
        return std::unexpected(read.error());
    return count;
}

} // namespace RetroManager
