#pragma once

#include <string>

#include "GDImage.h"

namespace RetroManagerTests
{

// Compares a composed picture with a small reference PNG committed under App/Tests/Data/MixReference/<name>.png, exactly (every channel of every
// pixel). With the environment variable RETRO_WRITE_MIX_REFERENCE=1 the picture is written as the reference instead (then look at the files and
// check them: the hand-computed pixels in the tests are what keeps a wrong reference from hiding a bug).
class TestMixReference
{
public:
    TestMixReference() = delete;

    // Fails the current test (with the first differing pixel) when the picture is not the reference.
    static void Check(const std::string& name, const GenericData::GDImage& image);
    static bool Writing();
};

} // namespace RetroManagerTests
