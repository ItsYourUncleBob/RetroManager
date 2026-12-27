#include "Scraper/Scrape/ImageSizeProbe.h"

#include <cstddef>
#include <cstdint>
#include <span>

#include "GDImage.h"

namespace RetroManager
{

namespace
{

unsigned Le16(std::string_view bytes, std::size_t at)
{
    return static_cast<unsigned char>(bytes[at]) | (static_cast<unsigned>(static_cast<unsigned char>(bytes[at + 1])) << 8);
}

unsigned Le24(std::string_view bytes, std::size_t at)
{
    return Le16(bytes, at) | (static_cast<unsigned>(static_cast<unsigned char>(bytes[at + 2])) << 16);
}

std::optional<ImageSizeProbe::Size> ProbeWebP(std::string_view bytes)
{
    if (bytes.size() < 30 || bytes.substr(0, 4) != "RIFF" || bytes.substr(8, 4) != "WEBP")
        return std::nullopt;
    const std::string_view chunk = bytes.substr(12, 4);
    ImageSizeProbe::Size size;
    if (chunk == "VP8 ")
    {
        // Frame tag (3 bytes), start code 9d 01 2a, then the 14-bit width and height.
        if (static_cast<unsigned char>(bytes[23]) != 0x9d || static_cast<unsigned char>(bytes[24]) != 0x01 || static_cast<unsigned char>(bytes[25]) != 0x2a)
            return std::nullopt;
        size.width = static_cast<int>(Le16(bytes, 26) & 0x3fff);
        size.height = static_cast<int>(Le16(bytes, 28) & 0x3fff);
    }
    else if (chunk == "VP8L")
    {
        if (static_cast<unsigned char>(bytes[20]) != 0x2f)
            return std::nullopt;
        const std::uint32_t bits = static_cast<std::uint32_t>(Le16(bytes, 21)) | (static_cast<std::uint32_t>(Le16(bytes, 23)) << 16);
        size.width = static_cast<int>(bits & 0x3fff) + 1;
        size.height = static_cast<int>((bits >> 14) & 0x3fff) + 1;
    }
    else if (chunk == "VP8X")
    {
        size.width = static_cast<int>(Le24(bytes, 24)) + 1;
        size.height = static_cast<int>(Le24(bytes, 27)) + 1;
    }
    else
        return std::nullopt;
    if (size.width <= 0 || size.height <= 0)
        return std::nullopt;
    return size;
}

} // namespace

std::optional<ImageSizeProbe::Size> ImageSizeProbe::Probe(std::string_view bytes)
{
    if (bytes.empty())
        return std::nullopt;
    if (std::optional<Size> webp = ProbeWebP(bytes))
        return webp;
    const std::expected<GenericData::GDImageInfo, GenericData::Error> info =
        GenericData::GDImage::Probe(std::span<const std::byte>(reinterpret_cast<const std::byte*>(bytes.data()), bytes.size()));
    if (!info || info->width <= 0 || info->height <= 0)
        return std::nullopt;
    return Size{info->width, info->height};
}

} // namespace RetroManager
