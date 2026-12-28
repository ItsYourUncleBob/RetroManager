#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "Color.h"
#include "GDImage.h"
#include "GDImageOps.h"

namespace RetroManagerTests
{

// Small images made in code for the image tests.
class TestPixels
{
public:
    TestPixels() = delete;

    static GenericData::Color At(const GenericData::GDImage& image, int x, int y)
    {
        const std::uint8_t* p = image.rgba.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(x)) * 4;
        return GenericData::Color{p[0], p[1], p[2], p[3]};
    }

    static void Set(GenericData::GDImage& image, int x, int y, GenericData::Color colour)
    {
        std::uint8_t* p = image.rgba.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(x)) * 4;
        p[0] = colour.r;
        p[1] = colour.g;
        p[2] = colour.b;
        p[3] = colour.a;
    }

    static std::shared_ptr<GenericData::GDImage> Solid(int width, int height, GenericData::Color colour)
    {
        return GenericData::GDImageOps::Create(width, height, colour);
    }

    // Left half `left`, right half `right`.
    static std::shared_ptr<GenericData::GDImage> TwoHalves(int width, int height, GenericData::Color left, GenericData::Color right)
    {
        auto image = Solid(width, height, left);
        for (int y = 0; y < height; ++y)
            for (int x = width / 2; x < width; ++x)
                Set(*image, x, y, right);
        return image;
    }

    // A picture where every pixel tells where it is: red = x * 16, green = y * 16 (for pictures up to 16 x 16), blue 128.
    static std::shared_ptr<GenericData::GDImage> Gradient(int width, int height)
    {
        auto image = Solid(width, height, GenericData::Color{0, 0, 0, 255});
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                Set(*image, x, y, GenericData::Color{static_cast<std::uint8_t>(x * 16), static_cast<std::uint8_t>(y * 16), 128, 255});
        return image;
    }

    // A checker of `cell` pixels in two opaque colours, with a transparent cell every fourth.
    static std::shared_ptr<GenericData::GDImage> Checker(int width, int height, int cell, GenericData::Color a, GenericData::Color b)
    {
        auto image = Solid(width, height, a);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                const int cx = x / cell;
                const int cy = y / cell;
                Set(*image, x, y, ((cx + cy) % 2 == 0) ? a : b);
                if (cx % 4 == 3 && cy % 4 == 3)
                    Set(*image, x, y, GenericData::Color{0, 0, 0, 0});
            }
        return image;
    }

    static bool Same(GenericData::Color a, GenericData::Color b, int tolerance = 0)
    {
        return std::abs(a.r - b.r) <= tolerance && std::abs(a.g - b.g) <= tolerance && std::abs(a.b - b.b) <= tolerance && std::abs(a.a - b.a) <= tolerance;
    }

    static std::string Text(GenericData::Color c)
    {
        return "(" + std::to_string(c.r) + "," + std::to_string(c.g) + "," + std::to_string(c.b) + "," + std::to_string(c.a) + ")";
    }
};

} // namespace RetroManagerTests
