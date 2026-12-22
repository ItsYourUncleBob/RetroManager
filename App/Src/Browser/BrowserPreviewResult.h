#pragma once

#include <cstdint>
#include <string>

#include "Browser/PreviewKind.h"
#include "GDImage.h"

namespace RetroManager
{

// What a preview worker found out about a file.
struct BrowserPreviewResult
{
    PreviewKind kind = PreviewKind::Other;
    // Image: the picture, reduced to fit the preview (null when it could not be decoded) and the size it has in the file.
    GenericData::GDImageHandle image;
    int imageWidth = 0;
    int imageHeight = 0;
    // Text: the first bytes as valid UTF-8; `truncated` when the file is longer; `binary` when it is not text after all.
    std::string text;
    bool truncated = false;
    bool binary = false;
    // Why there is no preview (too large, damaged, unreadable); empty when there is one or when nothing was asked.
    std::string error;
};

} // namespace RetroManager
