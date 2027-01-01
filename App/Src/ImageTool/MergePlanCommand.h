#pragma once

#include "ImageTool/ImageToolContext.h"
#include "ImageTool/ImageToolOptions.h"
#include "Sources/DiskImage.h"

namespace RetroManager
{

// merge-plan: compares the systems of the image with a collection and writes the plan. Nothing is written into the collection.
class MergePlanCommand
{
public:
    MergePlanCommand() = delete;

    [[nodiscard]] static int Run(const ImageToolOptions& options, ImageToolContext& context, const DiskImage& image);
};

} // namespace RetroManager
