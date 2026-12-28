#pragma once

#include <filesystem>
#include <string>

namespace RetroManager
{

// The answer of the matcher for one game.
struct PixelcadeMatch
{
    enum class Kind
    {
        // No file of the system scores 0.5 or more (or the system has no Pixelcade id or no files).
        None,
        // 0.5 up to (not including) 0.85: listed for review, never applied on its own.
        Questionable,
        // 0.85 or more: applied.
        Confident
    };

    Kind kind = Kind::None;
    double score = 0.0;
    // The best file: absolute path and file name; empty when Kind is None.
    std::filesystem::path file;
    std::string fileName;
};

} // namespace RetroManager
