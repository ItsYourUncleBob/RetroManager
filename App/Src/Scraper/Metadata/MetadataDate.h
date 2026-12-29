#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace RetroManager
{

// Release dates as the sources write them, in the game list form yyyyMMddThhmmss. No instances.
class MetadataDate
{
public:
    MetadataDate() = delete;

    // Reads a date of any precision the sources give: "1991" (becomes 19910101), "1991-06" (19910601), "1991-06-23", and a full ISO date and time
    // such as "1991-06-23T00:00:00-07:00" (only the date part counts: the time zone must not move the day). The separators may be '-', '/' or '.'.
    // The time part of the result is always 000000. Nothing is returned for text that is not a valid calendar date, or whose year is before 1950
    // or after 2100 (a source's "unknown" is 0000 or 1900, and is not a release date).
    [[nodiscard]] static std::optional<std::string> ToGameListForm(std::string_view text);
};

} // namespace RetroManager
