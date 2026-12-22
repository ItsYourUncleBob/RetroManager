#include "Sources/ImageRegion.h"

#include <format>
#include <limits>
#include <optional>

#include "Sources/CheckedMath.h"

namespace RetroManager
{

using GenericData::Error;

std::expected<void, Error> ImageRegion::Read(std::uint64_t offset, std::span<std::byte> out, std::string_view what) const
{
    if (m_file == nullptr)
        return std::unexpected(Error(std::format("{}: no image is open", what)));
    const std::optional<std::uint64_t> end = CheckedMath::Add(offset, out.size());
    if (!end || *end > m_length)
    {
        return std::unexpected(Error(std::format("{}: reading {} bytes at offset {} is outside the partition ({} bytes)", what, out.size(),
                                                 offset, m_length)));
    }
    std::expected<void, Error> result = m_file->Read(m_base + offset, out);
    if (!result)
        return std::unexpected(result.error().WithContext(what));
    return {};
}

std::expected<std::vector<std::byte>, Error> ImageRegion::Read(std::uint64_t offset, std::uint64_t length, std::string_view what) const
{
    // Check before allocating: a damaged size must not allocate gigabytes.
    const std::optional<std::uint64_t> end = CheckedMath::Add(offset, length);
    if (!end || *end > m_length)
    {
        return std::unexpected(Error(std::format("{}: reading {} bytes at offset {} is outside the partition ({} bytes)", what, length,
                                                 offset, m_length)));
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(length));
    std::expected<void, Error> result = Read(offset, std::span<std::byte>(bytes), what);
    if (!result)
        return std::unexpected(result.error());
    return bytes;
}

} // namespace RetroManager
