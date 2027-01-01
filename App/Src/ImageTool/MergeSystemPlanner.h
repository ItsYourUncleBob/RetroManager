#pragma once

#include <expected>

#include "Error.h"
#include "ImageTool/ImageToolContext.h"
#include "ImageTool/ImageToolProgress.h"
#include "ImageTool/MergeOfficialList.h"
#include "ImageTool/MergeSystemResult.h"
#include "Sources/FileSource.h"
#include "Systems/RetroSystemInfo.h"

namespace RetroManager
{

// Decides the rows of one system of an image (Docs/Design/ImageTool.md, "Merging into a collection"). Reads the image and the
// collection; writes nothing.
class MergeSystemPlanner
{
public:
    MergeSystemPlanner() = delete;

    // An Error when the system's folder of the image cannot be read.
    [[nodiscard]] static std::expected<MergeSystemResult, GenericData::Error> Plan(const FileSource& image, const FileSource& collection,
                                                                                   const RetroSystemInfo& system, const MergeOfficialList& official,
                                                                                   const ImageToolContext& context, ImageToolProgress& progress);

    // A file over this whose title the collection has is not hashed.
    static constexpr std::uint64_t LargeFile = 64ull * 1024 * 1024;
};

} // namespace RetroManager
