#pragma once

#include <atomic>
#include <cstdint>
#include <iosfwd>

#include "IByteSink.h"

namespace RetroManager
{

// Writes the blocks to a standard stream (binary).
class StreamSink : public GenericData::IByteSink
{
public:
    explicit StreamSink(std::ostream& stream, std::atomic<std::uint64_t>* counter = nullptr) : m_stream(stream), m_counter(counter) {}

    [[nodiscard]] std::expected<void, GenericData::Error> Write(std::span<const std::byte> block) override;

private:
    std::ostream& m_stream;
    std::atomic<std::uint64_t>* m_counter;
};

} // namespace RetroManager
