#pragma once

#include <optional>
#include <string_view>

namespace RetroManager
{

// The pixel size of an image read from the first bytes of the file (a prefix is enough: the peek of a dimension search downloads at most
// 256 KB). It is the library's GDImage::Probe (PNG, JPEG including progressive and EXIF segments, GIF, BMP, TGA) plus WebP (VP8, VP8L and
// VP8X), which the library does not read. SVG has no pixel size. No instances.
class ImageSizeProbe
{
public:
    ImageSizeProbe() = delete;

    struct Size
    {
        int width = 0;
        int height = 0;
    };

    // The size, or no value when the bytes are not (the start of) an image of these formats or end before the size is known.
    [[nodiscard]] static std::optional<Size> Probe(std::string_view bytes);
};

} // namespace RetroManager
