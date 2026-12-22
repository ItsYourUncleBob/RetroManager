#include "Hashing/HashingSink.h"

#include <algorithm>

namespace RetroManager
{

std::expected<void, GenericData::Error> HashingSink::Write(std::span<const std::byte> block)
{
    if (m_cancel != nullptr && m_cancel->load())
        return std::unexpected(GenericData::Error("Cancelled"));
    m_hasher.Update(block);
    if (m_bytesDone != nullptr)
    {
        const std::uint64_t add = std::min<std::uint64_t>(block.size(), m_limit - m_reported);
        m_reported += add;
        m_bytesDone->fetch_add(add);
    }
    return {};
}

} // namespace RetroManager
