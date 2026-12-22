#pragma once

#include <cstddef>
#include <vector>

#include "IByteSink.h"

namespace RetroManager
{

// A sink that collects everything in memory (small files, tests).
class MemoryByteSink : public GenericData::IByteSink
{
public:
    std::expected<void, GenericData::Error> Write(std::span<const std::byte> block) override;

    const std::vector<std::byte>& Bytes() const { return m_bytes; }

private:
    std::vector<std::byte> m_bytes;
};

} // namespace RetroManager
