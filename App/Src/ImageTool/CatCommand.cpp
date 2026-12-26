#include "ImageTool/CatCommand.h"

#include <ostream>

#include "ImageTool/ImageToolLines.h"
#include "ImageTool/ImageToolProgress.h"
#include "ImageTool/ShareArgument.h"
#include "ImageTool/StreamSink.h"

namespace RetroManager
{

int CatCommand::Run(const ImageToolOptions& options, ImageToolContext& context, const FileSource& source)
{
    const std::string path = ShareArgument::Normalize(options.paths.front());
    const std::expected<FileEntry, GenericData::Error> entry = source.Stat(path);
    std::string problem;
    if (!entry)
        problem = entry.error().ToString();
    else if (entry->kind == FileKind::Missing)
        problem = "does not exist in the image";
    else if (entry->kind != FileKind::File)
        problem = "is not a file";
    if (!problem.empty())
    {
        const std::lock_guard<std::mutex> lock(context.errMutex);
        ImageToolLines::WriteFailure(context.err, path, problem);
        return 1;
    }

    ImageToolProgress progress(context, 1, entry->size);
    StreamSink sink(context.out, progress.BytesCounter());
    const std::expected<std::uint64_t, GenericData::Error> copied = source.CopyFileTo(path, sink, 4 * 1024 * 1024, context.cancel);
    context.out.flush();
    if (!copied)
    {
        const std::lock_guard<std::mutex> lock(context.errMutex);
        ImageToolLines::WriteFailure(context.err, path, copied.error().ToString());
        return 1;
    }
    return 0;
}

} // namespace RetroManager
