#pragma once

#include <string>
#include <string_view>

namespace RetroManager
{

// Conversion between the UTF-16 big-endian bytes of a QString and the UTF-8 text of CacheString. Lossless in both directions for every
// UTF-16 string: a valid surrogate pair becomes one four-byte UTF-8 sequence, an unpaired surrogate becomes its own three-byte sequence
// (WTF-8), so that converting back gives the same code units. Text that is not valid UTF-8 or WTF-8 (it cannot come from the cache) is
// written with U+FFFD for each bad byte.
class Utf16Text
{
public:
    Utf16Text() = delete;

    // `bytes` holds an even number of bytes, two per UTF-16 code unit, high byte first.
    [[nodiscard]] static std::string FromUtf16BigEndian(std::string_view bytes);
    // Appends the UTF-16 big-endian form of `text` to `out`.
    static void AppendUtf16BigEndian(std::string& out, std::string_view text);
    // Number of bytes AppendUtf16BigEndian would append.
    [[nodiscard]] static std::size_t Utf16ByteLength(std::string_view text);
};

} // namespace RetroManager
