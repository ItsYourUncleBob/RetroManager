#pragma once

#include <string>
#include <string_view>

namespace RetroManager
{

// The hash text of a DAT file or of a game, in the one form the games store: lower-case hex of full width.
class DatHash
{
public:
    DatHash() = delete;

    // CRC-32: 1 to 8 hex digits, padded with zeros on the left to 8; anything else is empty.
    [[nodiscard]] static std::string Crc32(std::string_view text);
    // MD5: exactly 32 hex digits; anything else is empty.
    [[nodiscard]] static std::string Md5(std::string_view text);
    // SHA-1: exactly 40 hex digits; anything else is empty.
    [[nodiscard]] static std::string Sha1(std::string_view text);
    // The size as text: digits only, or -1 when it is not a number.
    [[nodiscard]] static long long Size(std::string_view text);

private:
    [[nodiscard]] static std::string Hex(std::string_view text, std::size_t minWidth, std::size_t width);
};

} // namespace RetroManager
