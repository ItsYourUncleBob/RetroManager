#include "Sources/Guid.h"

#include <format>

namespace RetroManager
{

namespace
{

std::uint32_t Byte(std::span<const std::byte, 16> bytes, std::size_t index)
{
    return static_cast<std::uint32_t>(bytes[index]);
}

} // namespace

Guid Guid::FromBytes(std::span<const std::byte, 16> b)
{
    Guid g;
    g.data1 = Byte(b, 0) | (Byte(b, 1) << 8) | (Byte(b, 2) << 16) | (Byte(b, 3) << 24);
    g.data2 = static_cast<std::uint16_t>(Byte(b, 4) | (Byte(b, 5) << 8));
    g.data3 = static_cast<std::uint16_t>(Byte(b, 6) | (Byte(b, 7) << 8));
    for (std::size_t i = 0; i < 8; ++i)
        g.data4[i] = static_cast<std::uint8_t>(b[8 + i]);
    return g;
}

void Guid::ToBytes(std::span<std::byte, 16> b) const
{
    b[0] = static_cast<std::byte>(data1);
    b[1] = static_cast<std::byte>(data1 >> 8);
    b[2] = static_cast<std::byte>(data1 >> 16);
    b[3] = static_cast<std::byte>(data1 >> 24);
    b[4] = static_cast<std::byte>(data2);
    b[5] = static_cast<std::byte>(data2 >> 8);
    b[6] = static_cast<std::byte>(data3);
    b[7] = static_cast<std::byte>(data3 >> 8);
    for (std::size_t i = 0; i < 8; ++i)
        b[8 + i] = static_cast<std::byte>(data4[i]);
}

std::string Guid::ToString() const
{
    return std::format("{:08X}-{:04X}-{:04X}-{:02X}{:02X}-{:02X}{:02X}{:02X}{:02X}{:02X}{:02X}", data1, data2, data3, data4[0], data4[1],
                       data4[2], data4[3], data4[4], data4[5], data4[6], data4[7]);
}

Guid Guid::LinuxFileSystemType()
{
    return Guid{0x0FC63DAFu, 0x8483, 0x4772, {0x8E, 0x79, 0x3D, 0x69, 0xD8, 0x47, 0x7D, 0xE4}};
}

Guid Guid::BasicDataType()
{
    return Guid{0xEBD0A0A2u, 0xB9E5, 0x4433, {0x87, 0xC0, 0x68, 0xB6, 0xB7, 0x26, 0x99, 0xC7}};
}

} // namespace RetroManager
