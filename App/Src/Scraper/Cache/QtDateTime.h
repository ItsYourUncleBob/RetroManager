#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

// A QDateTime as the Qt 6 data stream (Qt_6_0) holds it: the date as a signed 64-bit Julian day number, the time as milliseconds since
// midnight (0xFFFFFFFF for a null time), one byte for the time specification (0 local time, 1 UTC, 2 offset from UTC followed by the offset
// in seconds as a signed 32-bit integer). Held as read so that writing reproduces the bytes. See Docs/Design/ScrapeCache.md.
struct QtDateTime
{
    static constexpr std::int64_t NullJulianDay = INT64_MIN;
    static constexpr std::uint32_t NullMilliseconds = 0xFFFFFFFFu;
    static constexpr std::uint8_t SpecLocal = 0;
    static constexpr std::uint8_t SpecUtc = 1;
    static constexpr std::uint8_t SpecOffset = 2;

    std::int64_t julianDay = NullJulianDay;
    std::uint32_t milliseconds = NullMilliseconds;
    std::uint8_t spec = SpecLocal;
    // Only meaningful (and only stored) when spec is SpecOffset.
    std::int32_t offsetSeconds = 0;

    // False for the null date and time of a default constructed QDateTime.
    bool IsValid() const { return julianDay != NullJulianDay && milliseconds != NullMilliseconds; }
    // Whole days from this date to `later` (QDateTime::daysTo: calendar dates, the time of day is ignored).
    std::int64_t DaysTo(const QtDateTime& later) const { return later.julianDay - julianDay; }
    // "2026-12-27T13:05:09.250Z" (Z for UTC, "+hh:mm" for an offset, nothing for local time); "invalid" for a null value.
    std::string ToString() const;
    // The current local date and time.
    static QtDateTime NowLocal();

    bool operator==(const QtDateTime& other) const = default;
};

} // namespace RetroManager
