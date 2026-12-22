#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace RetroManager
{

// CRC-32 (the zlib / GPT polynomial 0xEDB88320). Used to check GPT headers and entry arrays.
class Crc32
{
public:
    Crc32() = delete;

    // The CRC of the bytes; Compute("123456789") is 0xCBF43926.
    [[nodiscard]] static std::uint32_t Compute(std::span<const std::byte> bytes)
    {
        std::uint32_t crc = 0xFFFFFFFFu;
        for (const std::byte b : bytes)
        {
            crc ^= static_cast<std::uint32_t>(b);
            for (int bit = 0; bit < 8; ++bit)
                crc = (crc & 1u) != 0 ? (crc >> 1) ^ 0xEDB88320u : (crc >> 1);
        }
        return crc ^ 0xFFFFFFFFu;
    }
};

} // namespace RetroManager
