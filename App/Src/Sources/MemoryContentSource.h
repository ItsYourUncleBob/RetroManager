#pragma once

#include <vector>

#include "IReadSource.h"

namespace RetroManager
{

// A file whose bytes are in memory (from the old InlineContentSource).
class MemoryContentSource : public GenericData::IReadSource
{
public:
    explicit MemoryContentSource(std::vector<std::byte> bytes) : m_bytes(std::move(bytes)) {}

    std::uint64_t Size() const override { return m_bytes.size(); }
    std::expected<std::size_t, GenericData::Error> Read(std::uint64_t offset, std::span<std::byte> out) override;

private:
    std::vector<std::byte> m_bytes;
};

} // namespace RetroManager
