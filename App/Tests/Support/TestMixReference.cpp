#include "Support/TestMixReference.h"

#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>

#include "GDPngEncoder.h"

namespace RetroManagerTests
{

using namespace GenericData;

bool TestMixReference::Writing()
{
    char* value = nullptr;
    std::size_t length = 0;
    const bool set = _dupenv_s(&value, &length, "RETRO_WRITE_MIX_REFERENCE") == 0 && value != nullptr;
    const bool on = set && std::string(value) == "1";
    std::free(value);
    return on;
}

void TestMixReference::Check(const std::string& name, const GDImage& image)
{
    const std::filesystem::path file = std::filesystem::path(RETRO_TEST_DATA_DIR) / "MixReference" / (name + ".png");
    REQUIRE_MESSAGE(image.width <= 64, "a reference picture is at most 64 x 64");
    REQUIRE_MESSAGE(image.height <= 64, "a reference picture is at most 64 x 64");
    if (Writing())
    {
        std::filesystem::create_directories(file.parent_path());
        const auto written = GDPngEncoder::EncodeToFile(image, file);
        REQUIRE_MESSAGE(written.has_value(), name);
        return;
    }
    const auto reference = GDImage::DecodeFile(file);
    REQUIRE_MESSAGE(reference.has_value(), "the reference picture " << file.generic_string() << " is missing or damaged (RETRO_WRITE_MIX_REFERENCE=1 writes it)");
    REQUIRE_MESSAGE((*reference)->width == image.width, name << ": width " << image.width << " but the reference is " << (*reference)->width);
    REQUIRE_MESSAGE((*reference)->height == image.height, name << ": height " << image.height << " but the reference is " << (*reference)->height);
    for (int y = 0; y < image.height; ++y)
        for (int x = 0; x < image.width; ++x)
        {
            const std::size_t at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(x)) * 4;
            for (int c = 0; c < 4; ++c)
            {
                if (image.rgba[at + static_cast<std::size_t>(c)] != (*reference)->rgba[at + static_cast<std::size_t>(c)])
                {
                    FAIL(name << ": pixel (" << x << "," << y << ") channel " << c << " is " << static_cast<int>(image.rgba[at + static_cast<std::size_t>(c)])
                              << " but the reference has " << static_cast<int>((*reference)->rgba[at + static_cast<std::size_t>(c)]));
                }
            }
        }
}

} // namespace RetroManagerTests
