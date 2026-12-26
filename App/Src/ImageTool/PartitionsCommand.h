#pragma once

#include "ImageTool/ImageToolContext.h"
#include "ImageTool/ImageToolOptions.h"

namespace RetroManager
{

// partitions <image>: one JSON line per partition of the GPT (index, name, type and partition GUID, start, size, role, and the
// file system of the SHARE partition), then the summary. Exit code 0, or 3 when the partition table cannot be read.
class PartitionsCommand
{
public:
    PartitionsCommand() = delete;

    [[nodiscard]] static int Run(const ImageToolOptions& options, ImageToolContext& context);
};

} // namespace RetroManager
