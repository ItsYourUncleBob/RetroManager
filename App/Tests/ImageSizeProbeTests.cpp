// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <cstdint>
#include <string>

#include "Scraper/Scrape/ImageSizeProbe.h"
#include "Scraper/Scrape/ScrapeImageCheck.h"
#include "Support/TestPng.h"

using namespace RetroManager;
using RetroManagerTests::TestPng;

namespace
{

std::string Be16(unsigned value)
{
    return std::string{static_cast<char>(value >> 8), static_cast<char>(value & 0xff)};
}

std::string Le16(unsigned value)
{
    return std::string{static_cast<char>(value & 0xff), static_cast<char>(value >> 8)};
}

std::string Le32(std::uint32_t value)
{
    std::string text;
    for (int i = 0; i < 4; ++i)
        text.push_back(static_cast<char>((value >> (8 * i)) & 0xff));
    return text;
}

std::string PngBytes(int width, int height)
{
    const std::vector<std::byte> bytes = TestPng::Build(width, height);
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

// A JPEG whose headers hold an EXIF-like APP1 segment of `exifBytes` before the frame header (0xC0 baseline, 0xC2 progressive).
std::string JpegBytes(int width, int height, bool progressive, std::size_t exifBytes)
{
    std::string jpeg("\xff\xd8", 2);
    jpeg += std::string("\xff\xe1", 2) + Be16(static_cast<unsigned>(exifBytes + 2)) + std::string(exifBytes, 'E');
    jpeg += std::string("\xff\xdb", 2) + Be16(67) + std::string(1, '\0') + std::string(64, '\x10');
    jpeg += std::string("\xff", 1) + std::string(1, progressive ? '\xc2' : '\xc0') + Be16(17) + std::string(1, '\x08') + Be16(height) + Be16(width);
    jpeg += std::string("\x03\x01\x22\x00\x02\x11\x01\x03\x11\x01", 10);
    jpeg += std::string("\xff\xda", 2) + Be16(12) + std::string(10, '\0');
    return jpeg;
}

std::string GifBytes(int width, int height)
{
    return "GIF89a" + Le16(width) + Le16(height) + std::string("\xf7\x00\x00", 3) + std::string(32, '\0');
}

std::string BmpBytes(int width, int height)
{
    return std::string("BM") + Le32(100) + Le32(0) + Le32(54) + Le32(40) + Le32(width) + Le32(height) + Le16(1) + Le16(24) + Le32(0) + std::string(16, '\0');
}

std::string WebPLossy(int width, int height)
{
    std::string data = "RIFF" + Le32(40) + "WEBPVP8 " + Le32(24);
    data += std::string("\x30\x01\x00", 3) + std::string("\x9d\x01\x2a", 3) + Le16(width) + Le16(height) + std::string(10, '\0');
    return data;
}

std::string WebPLossless(int width, int height)
{
    const std::uint32_t bits = static_cast<std::uint32_t>(width - 1) | (static_cast<std::uint32_t>(height - 1) << 14);
    return "RIFF" + Le32(40) + "WEBPVP8L" + Le32(16) + std::string("\x2f", 1) + Le32(bits) + std::string(12, '\0');
}

std::string WebPExtended(int width, int height)
{
    auto le24 = [](unsigned value) { return std::string{static_cast<char>(value & 0xff), static_cast<char>((value >> 8) & 0xff), static_cast<char>((value >> 16) & 0xff)}; };
    return "RIFF" + Le32(40) + "WEBPVP8X" + Le32(10) + std::string("\x00\x00\x00\x00", 4) + le24(width - 1) + le24(height - 1) + std::string(12, '\0');
}

} // namespace

TEST_CASE("ImageSizeProbe reads the size of every format the sources serve")
{
    const auto png = ImageSizeProbe::Probe(PngBytes(40, 24));
    REQUIRE(png.has_value());
    CHECK(png->width == 40);
    CHECK(png->height == 24);

    const auto jpeg = ImageSizeProbe::Probe(JpegBytes(640, 480, false, 30));
    REQUIRE(jpeg.has_value());
    CHECK(jpeg->width == 640);
    CHECK(jpeg->height == 480);

    const auto gif = ImageSizeProbe::Probe(GifBytes(31, 17));
    REQUIRE(gif.has_value());
    CHECK(gif->width == 31);
    CHECK(gif->height == 17);

    const auto bmp = ImageSizeProbe::Probe(BmpBytes(20, 10));
    REQUIRE(bmp.has_value());
    CHECK(bmp->width == 20);
    CHECK(bmp->height == 10);

    for (const std::string& webp : {WebPLossy(321, 123), WebPLossless(321, 123), WebPExtended(321, 123)})
    {
        const auto size = ImageSizeProbe::Probe(webp);
        REQUIRE(size.has_value());
        CHECK(size->width == 321);
        CHECK(size->height == 123);
    }
}

TEST_CASE("ImageSizeProbe reads a progressive JPEG with a large EXIF segment from a prefix")
{
    const std::string jpeg = JpegBytes(1024, 768, true, 40000);
    const auto size = ImageSizeProbe::Probe(jpeg);
    REQUIRE(size.has_value());
    CHECK(size->width == 1024);
    CHECK(size->height == 768);
    // Cut right after the frame header: the rest of the file is not needed.
    const std::size_t frameEnd = 2 + 2 + 2 + 40000 + 2 + 2 + 65 + 2 + 2 + 17 - 2;
    const auto prefix = ImageSizeProbe::Probe(std::string_view(jpeg).substr(0, frameEnd + 4));
    REQUIRE(prefix.has_value());
    CHECK(prefix->width == 1024);
}

TEST_CASE("ImageSizeProbe works on a truncated PNG and refuses what is not an image")
{
    const std::string png = PngBytes(64, 48);
    const auto head = ImageSizeProbe::Probe(std::string_view(png).substr(0, 41));
    REQUIRE(head.has_value());
    CHECK(head->width == 64);
    CHECK(head->height == 48);

    CHECK_FALSE(ImageSizeProbe::Probe(std::string_view(png).substr(0, 12)).has_value());
    CHECK_FALSE(ImageSizeProbe::Probe("").has_value());
    CHECK_FALSE(ImageSizeProbe::Probe("NOMEDIA").has_value());
    CHECK_FALSE(ImageSizeProbe::Probe("<html><body>Not found</body></html>").has_value());
    CHECK_FALSE(ImageSizeProbe::Probe("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"10\" height=\"10\"></svg>").has_value());
    CHECK_FALSE(ImageSizeProbe::Probe(WebPLossy(10, 10).substr(0, 26)).has_value());
}

TEST_CASE("ScrapeImageCheck accepts images and refuses error bodies, NOMEDIA and truncated starts")
{
    CHECK(ScrapeImageCheck::LooksLikeValidImage(PngBytes(8, 8)));
    CHECK(ScrapeImageCheck::LooksLikeValidImage(JpegBytes(8, 8, false, 4)));
    CHECK(ScrapeImageCheck::LooksLikeValidImage(GifBytes(8, 8)));
    CHECK(ScrapeImageCheck::LooksLikeValidImage(BmpBytes(8, 8)));
    CHECK(ScrapeImageCheck::LooksLikeValidImage(WebPLossy(8, 8)));
    CHECK_FALSE(ScrapeImageCheck::LooksLikeValidImage("NOMEDIA"));
    CHECK_FALSE(ScrapeImageCheck::LooksLikeValidImage("<html><body>503 Service Unavailable</body></html>"));
    CHECK_FALSE(ScrapeImageCheck::LooksLikeValidImage(PngBytes(8, 8).substr(0, 10)));
    CHECK_FALSE(ScrapeImageCheck::LooksLikeValidImage(""));

    CHECK(ScrapeImageCheck::LooksLikeValidSvg("<?xml version=\"1.0\"?><svg xmlns=\"http://www.w3.org/2000/svg\"></svg>"));
    CHECK_FALSE(ScrapeImageCheck::LooksLikeValidSvg("<svg/>"));
    CHECK_FALSE(ScrapeImageCheck::LooksLikeValidSvg(PngBytes(8, 8)));

    CHECK(ScrapeImageCheck::IsNoMediaSentinel("NOMEDIA"));
    CHECK(ScrapeImageCheck::IsNoMediaSentinel("  nomedia\r\n"));
    CHECK_FALSE(ScrapeImageCheck::IsNoMediaSentinel("NOMEDIA found"));
    CHECK_FALSE(ScrapeImageCheck::IsNoMediaSentinel(""));
}
