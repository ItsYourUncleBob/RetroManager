#pragma once

#include <string>

#include "Data/RetroEnums.h"

namespace RetroManager
{

// One image operation of a layer (ImageClip, ImageResize or ImageTransform) as plain values; applied in the order of the layer's children.
struct MixOperation
{
    enum class Kind
    {
        Clip,
        Resize,
        Transform
    };

    Kind kind = Kind::Clip;
    // The name of the operation item, for messages.
    std::string name;

    // Clip: the window anchor and size in pixels (0 on an axis: the full extent).
    ClipAnchor clipAnchor = ClipAnchor::Center;
    double clipWidth = 0.0;
    double clipHeight = 0.0;

    // Resize: 0 means unused.
    ResizeMethod method = ResizeMethod::Uniform;
    int targetWidth = 0;
    int targetHeight = 0;
    double scaleWidth = 0.0;
    double scaleHeight = 0.0;

    // Transform: degrees clockwise about the image's own centre first, then the translation in pixels.
    double translateX = 0.0;
    double translateY = 0.0;
    double rotation = 0.0;

    bool operator==(const MixOperation&) const = default;
};

} // namespace RetroManager
