#include "Sources/MemoryByteSink.h"

namespace RetroManager
{

std::expected<void, GenericData::Error> MemoryByteSink::Write(std::span<const std::byte> block)
{
    m_bytes.insert(m_bytes.end(), block.begin(), block.end());
    return {};
}

} // namespace RetroManager
