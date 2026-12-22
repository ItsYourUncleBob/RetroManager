#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace RetroManagerTests
{

// Little-endian byte writing and made-up content for the disk image tests.
class TestBytes
{
public:
    TestBytes() = delete;

    static void Put16(std::span<std::byte> bytes, std::size_t offset, std::uint16_t value);
    static void Put32(std::span<std::byte> bytes, std::size_t offset, std::uint32_t value);
    static void Put64(std::span<std::byte> bytes, std::size_t offset, std::uint64_t value);
    // CRC-32 (the library's) of the bytes.
    static std::uint32_t Crc32(std::span<const std::byte> bytes);
    static std::uint16_t Get16(std::span<const std::byte> bytes, std::size_t offset);
    static std::uint32_t Get32(std::span<const std::byte> bytes, std::size_t offset);

    // The bytes of the text.
    static std::vector<std::byte> FromText(std::string_view text);
    static std::string ToText(std::span<const std::byte> bytes);
    // `size` bytes of a repeatable pseudo-random sequence (a simple generator; the same seed gives the same bytes), so that
    // a wrong block or offset shows as a difference.
    static std::vector<std::byte> Pattern(std::size_t size, std::uint32_t seed);
};

} // namespace RetroManagerTests
