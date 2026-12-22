#include "Sources/ImageFile.h"

#include <format>
#include <limits>
#include <optional>
#include <system_error>

#include "Path.h"
#include "Sources/CheckedMath.h"

namespace RetroManager
{

using GenericData::Error;

std::expected<std::unique_ptr<ImageFile>, Error> ImageFile::Open(const std::filesystem::path& path)
{
    std::error_code ec;
    const std::uintmax_t size = std::filesystem::file_size(path, ec);
    if (ec)
        return std::unexpected(Error(std::format("cannot read the size of '{}': {}", GenericData::Path::ToNativeUtf8(path), ec.message())));

    std::unique_ptr<ImageFile> file(new ImageFile());
    file->m_path = path;
    file->m_size = static_cast<std::uint64_t>(size);
    file->m_stream.open(path, std::ios::binary | std::ios::in);
    if (!file->m_stream.is_open())
        return std::unexpected(Error(std::format("cannot open '{}' for reading", GenericData::Path::ToNativeUtf8(path))));
    return file;
}

std::expected<void, Error> ImageFile::Read(std::uint64_t offset, std::span<std::byte> out) const
{
    if (out.empty())
        return {};
    const std::optional<std::uint64_t> end = CheckedMath::Add(offset, out.size());
    if (!end || *end > m_size)
    {
        return std::unexpected(Error(std::format("read of {} bytes at offset {} is beyond the end of '{}' ({} bytes)", out.size(), offset,
                                                 GenericData::Path::ToNativeUtf8(m_path), m_size)));
    }
    if (offset > static_cast<std::uint64_t>(std::numeric_limits<std::streamoff>::max()))
        return std::unexpected(Error(std::format("offset {} is too large", offset)));

    const std::lock_guard<std::mutex> lock(m_mutex);
    m_stream.clear();
    m_stream.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    m_stream.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
    if (m_stream.gcount() != static_cast<std::streamsize>(out.size()))
    {
        return std::unexpected(Error(std::format("short read of {} bytes at offset {} from '{}' (the file changed or the disk failed)",
                                                 out.size(), offset, GenericData::Path::ToNativeUtf8(m_path))));
    }
    return {};
}

} // namespace RetroManager
