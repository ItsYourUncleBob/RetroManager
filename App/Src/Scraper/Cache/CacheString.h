#pragma once

#include <string>
#include <string_view>

namespace RetroManager
{

// A QString of the scrape cache. The old cache tells a null string (0xFFFFFFFF on disk) from an empty one (length 0), and writing a file
// again must reproduce both, so the two are kept apart. The text is UTF-8, except that a UTF-16 code unit that is part of no valid pair
// (an unpaired surrogate) is kept as its own three bytes (WTF-8): every UTF-16 string the old tool can hold converts to this text and back
// without losing a bit (Utf16Text).
//
// A default constructed value is null, like a default constructed QString. Comparisons for lookups use `text` only (QString compares a null
// and an empty string as equal too); operator== compares both fields and is for tests and byte-exact checks.
struct CacheString
{
    std::string text;
    bool isNull = true;

    CacheString() = default;
    CacheString(std::string value) : text(std::move(value)), isNull(false) {}
    CacheString(std::string_view value) : text(value), isNull(false) {}
    CacheString(const char* value) : text(value), isNull(false) {}

    static CacheString Null() { return CacheString(); }

    bool IsEmpty() const { return text.empty(); }
    // The text, empty for a null string.
    const std::string& Text() const { return text; }

    bool operator==(const CacheString& other) const = default;
};

} // namespace RetroManager
