#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

#include "Error.h"
#include "Scraper/Cache/CacheString.h"
#include "Scraper/Cache/QtDateTime.h"

namespace RetroManager
{

// Reads the subset of the Qt 6 QDataStream format (version Qt_6_0, big-endian) that the scrape cache uses, from a buffer in memory. See
// Docs/Design/ScrapeCache.md.
//
// A failure is sticky, like the status of a QDataStream: the first read that cannot be satisfied (truncated data, a length that does not fit,
// an odd byte length for a string) records an Error with the byte offset and every later read returns zero without moving. Nothing is read past
// the end of the buffer and no length is trusted before it has been checked against the bytes that remain.
class QtStreamReader
{
public:
    // The buffer must outlive the reader.
    explicit QtStreamReader(std::string_view data);

    bool ReadBool();
    std::uint8_t ReadU8();
    std::int32_t ReadI32();
    std::uint32_t ReadU32();
    std::int64_t ReadI64();
    std::uint64_t ReadU64();
    // u32 byte length, then UTF-16BE; 0xFFFFFFFF is the null string.
    CacheString ReadString();
    QtDateTime ReadDateTime();
    // A u32 element count (of a list or a hash). It fails, and returns 0, when `count * minimumElementBytes` is more than the bytes that remain,
    // so a caller may reserve `count` elements.
    std::uint32_t ReadCount(std::size_t minimumElementBytes);

    // Records a failure at the current offset (for a value that is read correctly but is not acceptable). Does nothing when one is recorded.
    void Fail(std::string message);

    bool Ok() const { return m_ok; }
    // Offset of the next byte.
    std::size_t Offset() const { return m_offset; }
    std::size_t Remaining() const { return m_data.size() - m_offset; }
    bool AtEnd() const { return m_offset == m_data.size(); }
    // The recorded failure, or success.
    std::expected<void, GenericData::Error> Status() const;

private:
    // The next `count` bytes, or an empty view after recording a failure.
    std::string_view Take(std::size_t count, const char* what);
    std::uint64_t ReadBigEndian(std::size_t byteCount, const char* what);

    std::string_view m_data;
    std::size_t m_offset = 0;
    bool m_ok = true;
    std::string m_message;
    std::size_t m_failureOffset = 0;
};

} // namespace RetroManager
