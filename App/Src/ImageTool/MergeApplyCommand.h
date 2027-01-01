#pragma once

#include "ImageTool/ImageToolContext.h"
#include "ImageTool/ImageToolOptions.h"
#include "Sources/DiskImage.h"

namespace RetroManager
{

// merge-apply: copies the games of the "add" rows of a plan into the collection and adds them to its game lists. Every row is checked
// again first; nothing is overwritten or deleted. With --dry-run nothing is written.
class MergeApplyCommand
{
public:
    MergeApplyCommand() = delete;

    [[nodiscard]] static int Run(const ImageToolOptions& options, ImageToolContext& context, const DiskImage& image);
};

} // namespace RetroManager
