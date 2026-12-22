#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RetroManagerTests
{

// Writes a small PNG for the tests (RGBA, 8 bits, no filter, the pixel data in stored deflate blocks, so no compressor is needed). The
// picture is a made-up gradient with a different colour in each quarter, so that a test can tell it from another one.
class TestPng
{
public:
    TestPng() = delete;

    static std::vector<std::byte> Build(int width, int height);
    // The colour of the pixel as Build makes it.
    static void PixelAt(int width, int height, int x, int y, std::uint8_t rgba[4]);
};

} // namespace RetroManagerTests
