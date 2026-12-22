#pragma once

#include <cstdint>
#include <string_view>

#include "Browser/PreviewKind.h"

namespace RetroManager
{

// Decides from the file name how the browser previews a file, and holds the limits of previews.
class PreviewClassifier
{
public:
    PreviewClassifier() = delete;

    // By the last extension, any case.
    [[nodiscard]] static PreviewKind Classify(std::string_view fileName);

    // A picture file larger than this is not decoded (a preview of a large media file is not worth the wait).
    static constexpr std::uint64_t MaxImageFileBytes = 32ull * 1024 * 1024;
    // A picture with more pixels than this is refused by the decoder before it allocates.
    static constexpr std::uint64_t MaxImagePixels = 16ull * 1024 * 1024;
    // A decoded picture is reduced to fit this many pixels on a side, so a large picture does not hold much memory.
    static constexpr int MaxPreviewSide = 1024;
    // How much of a text file is read.
    static constexpr std::size_t MaxTextBytes = 4096;
};

} // namespace RetroManager
