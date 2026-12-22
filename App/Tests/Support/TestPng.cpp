#include "Support/TestPng.h"

#include <algorithm>
#include <span>

#include "Support/TestBytes.h"

namespace RetroManagerTests
{

namespace
{

void PutBig32(std::vector<std::byte>& out, std::uint32_t value)
{
    out.push_back(static_cast<std::byte>(value >> 24));
    out.push_back(static_cast<std::byte>(value >> 16));
    out.push_back(static_cast<std::byte>(value >> 8));
    out.push_back(static_cast<std::byte>(value));
}

void PutChunk(std::vector<std::byte>& out, const char* type, const std::vector<std::byte>& data)
{
    PutBig32(out, static_cast<std::uint32_t>(data.size()));
    std::vector<std::byte> body;
    for (int i = 0; i < 4; ++i)
        body.push_back(static_cast<std::byte>(type[i]));
    body.insert(body.end(), data.begin(), data.end());
    out.insert(out.end(), body.begin(), body.end());
    PutBig32(out, TestBytes::Crc32(body));
}

std::uint32_t Adler32(const std::vector<std::byte>& data)
{
    std::uint32_t a = 1;
    std::uint32_t b = 0;
    for (const std::byte byte : data)
    {
        a = (a + static_cast<std::uint32_t>(byte)) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

} // namespace

void TestPng::PixelAt(int width, int height, int x, int y, std::uint8_t rgba[4])
{
    const bool right = x >= width / 2;
    const bool bottom = y >= height / 2;
    rgba[0] = static_cast<std::uint8_t>(right ? 200 : 40);
    rgba[1] = static_cast<std::uint8_t>(bottom ? 180 : 60);
    rgba[2] = static_cast<std::uint8_t>(30 + (x * 200) / std::max(width, 1));
    rgba[3] = 255;
}

std::vector<std::byte> TestPng::Build(int width, int height)
{
    std::vector<std::byte> raw;
    for (int y = 0; y < height; ++y)
    {
        raw.push_back(std::byte{0});
        for (int x = 0; x < width; ++x)
        {
            std::uint8_t pixel[4];
            PixelAt(width, height, x, y, pixel);
            for (const std::uint8_t channel : pixel)
                raw.push_back(static_cast<std::byte>(channel));
        }
    }
    // zlib: header, stored blocks of at most 65535 bytes, Adler-32.
    std::vector<std::byte> zlib = {std::byte{0x78}, std::byte{0x01}};
    for (std::size_t offset = 0; offset < raw.size() || offset == 0;)
    {
        const std::size_t length = std::min<std::size_t>(65535, raw.size() - offset);
        const bool last = offset + length >= raw.size();
        zlib.push_back(last ? std::byte{1} : std::byte{0});
        zlib.push_back(static_cast<std::byte>(length & 0xFF));
        zlib.push_back(static_cast<std::byte>(length >> 8));
        zlib.push_back(static_cast<std::byte>(~length & 0xFF));
        zlib.push_back(static_cast<std::byte>((~length >> 8) & 0xFF));
        zlib.insert(zlib.end(), raw.begin() + static_cast<std::ptrdiff_t>(offset), raw.begin() + static_cast<std::ptrdiff_t>(offset + length));
        offset += length;
        if (last)
            break;
    }
    PutBig32(zlib, Adler32(raw));

    std::vector<std::byte> png = {std::byte{0x89}, std::byte{'P'}, std::byte{'N'}, std::byte{'G'}, std::byte{0x0D}, std::byte{0x0A}, std::byte{0x1A}, std::byte{0x0A}};
    std::vector<std::byte> header;
    PutBig32(header, static_cast<std::uint32_t>(width));
    PutBig32(header, static_cast<std::uint32_t>(height));
    header.push_back(std::byte{8});  // bit depth
    header.push_back(std::byte{6});  // RGBA
    header.push_back(std::byte{0});  // deflate
    header.push_back(std::byte{0});  // filter method
    header.push_back(std::byte{0});  // no interlace
    PutChunk(png, "IHDR", header);
    PutChunk(png, "IDAT", zlib);
    PutChunk(png, "IEND", {});
    return png;
}

} // namespace RetroManagerTests
