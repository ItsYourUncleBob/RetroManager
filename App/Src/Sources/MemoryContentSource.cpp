#include "Sources/MemoryContentSource.h"

#include <algorithm>
#include <cstring>

namespace RetroManager
{

std::expected<std::size_t, GenericData::Error> MemoryContentSource::Read(std::uint64_t offset, std::span<std::byte> out) const
{
    if (offset >= m_bytes.size())
        return std::size_t{0};
    const std::size_t count = std::min<std::size_t>(out.size(), m_bytes.size() - static_cast<std::size_t>(offset));
    std::memcpy(out.data(), m_bytes.data() + offset, count);
    return count;
}

} // namespace RetroManager
