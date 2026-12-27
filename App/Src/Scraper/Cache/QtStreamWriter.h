#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "Scraper/Cache/CacheString.h"
#include "Scraper/Cache/QtDateTime.h"

namespace RetroManager
{

// Writes the subset of the Qt 6 QDataStream format (Qt_6_0, big-endian) that the scrape cache uses, into a buffer in memory. The counterpart
// of QtStreamReader.
class QtStreamWriter
{
public:
    void WriteBool(bool value);
    void WriteU8(std::uint8_t value);
    void WriteI32(std::int32_t value);
    void WriteU32(std::uint32_t value);
    void WriteI64(std::int64_t value);
    void WriteU64(std::uint64_t value);
    // A null string is written as 0xFFFFFFFF, any other as its UTF-16BE byte length and the bytes.
    void WriteString(const CacheString& value);
    void WriteDateTime(const QtDateTime& value);
    // A count (of a list or a hash) as u32; throws std::length_error above 2^32 - 1.
    void WriteCount(std::size_t count);

    void Reserve(std::size_t bytes) { m_bytes.reserve(bytes); }
    const std::string& Bytes() const { return m_bytes; }
    std::string TakeBytes() { return std::move(m_bytes); }

private:
    void WriteBigEndian(std::uint64_t value, int byteCount);

    std::string m_bytes;
};

} // namespace RetroManager
