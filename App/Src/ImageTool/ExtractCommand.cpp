#include "ImageTool/ExtractCommand.h"

#include "ImageTool/ExtractDestination.h"
#include "ImageTool/ExtractSession.h"
#include "ImageTool/ImageToolLines.h"
#include "ImageTool/ImageToolProgress.h"
#include "ImageTool/PathInput.h"
#include "Path.h"

namespace RetroManager
{

int ExtractCommand::Run(const ImageToolOptions& options, ImageToolContext& context, const DiskImage& image)
{
    const std::expected<std::vector<std::string>, GenericData::Error> paths = PathInput::Collect(options, context);
    if (!paths)
    {
        ImageToolLines::WriteFailure(context.out, options.fromListFile, paths.error().ToString());
        return 2;
    }

    std::uint64_t totalBytes = 0;
    for (const std::string& path : *paths)
    {
        const std::expected<FileEntry, GenericData::Error> entry = image.Stat(path);
        if (entry && entry->kind == FileKind::File)
            totalBytes += entry->size;
    }
    ImageToolProgress progress(context, paths->size(), totalBytes);
    ExtractSession session(context, image, image.ImagePath(), GenericData::Path::FromUtf8(options.to), progress, "extract");
    for (const std::string& path : *paths)
    {
        const std::expected<std::vector<std::string>, GenericData::Error> parts = ExtractDestination::Parts(path, options.flat, options.strip);
        if (!parts)
        {
            session.Fail(path, parts.error().ToString());
            continue;
        }
        if (!session.ExtractFile(path, *parts))
            break;
    }
    return session.Finish();
}

} // namespace RetroManager
