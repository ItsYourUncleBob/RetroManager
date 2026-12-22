#include "Support/TestBytes.h"

#include "Crc32.h"

namespace RetroManagerTests
{

std::uint32_t TestBytes::Crc32(std::span<const std::byte> bytes)
{
    GenericData::Crc32 crc;
    crc.Update(bytes);
    return crc.Final();
}

void TestBytes::Put16(std::span<std::byte> bytes, std::size_t offset, std::uint16_t value)
{
    for (std::size_t i = 0; i < 2; ++i)
        bytes[offset + i] = static_cast<std::byte>(value >> (8 * i));
}

void TestBytes::Put32(std::span<std::byte> bytes, std::size_t offset, std::uint32_t value)
{
    for (std::size_t i = 0; i < 4; ++i)
        bytes[offset + i] = static_cast<std::byte>(value >> (8 * i));
}

void TestBytes::Put64(std::span<std::byte> bytes, std::size_t offset, std::uint64_t value)
{
    for (std::size_t i = 0; i < 8; ++i)
        bytes[offset + i] = static_cast<std::byte>(value >> (8 * i));
}

std::uint16_t TestBytes::Get16(std::span<const std::byte> bytes, std::size_t offset)
{
    return static_cast<std::uint16_t>(static_cast<unsigned>(bytes[offset]) | (static_cast<unsigned>(bytes[offset + 1]) << 8));
}

std::uint32_t TestBytes::Get32(std::span<const std::byte> bytes, std::size_t offset)
{
    return static_cast<std::uint32_t>(Get16(bytes, offset)) | (static_cast<std::uint32_t>(Get16(bytes, offset + 2)) << 16);
}

std::vector<std::byte> TestBytes::FromText(std::string_view text)
{
    std::vector<std::byte> bytes(text.size());
    for (std::size_t i = 0; i < text.size(); ++i)
        bytes[i] = static_cast<std::byte>(text[i]);
    return bytes;
}

std::string TestBytes::ToText(std::span<const std::byte> bytes)
{
    std::string text(bytes.size(), '\0');
    for (std::size_t i = 0; i < bytes.size(); ++i)
        text[i] = static_cast<char>(bytes[i]);
    return text;
}

std::vector<std::byte> TestBytes::Pattern(std::size_t size, std::uint32_t seed)
{
    std::vector<std::byte> bytes(size);
    std::uint32_t state = seed * 2654435761u + 12345u;
    for (std::size_t i = 0; i < size; ++i)
    {
        state = state * 1664525u + 1013904223u;
        bytes[i] = static_cast<std::byte>(state >> 24);
    }
    return bytes;
}

} // namespace RetroManagerTests
