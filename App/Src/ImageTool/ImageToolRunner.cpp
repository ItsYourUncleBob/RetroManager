#include "ImageTool/ImageToolRunner.h"

#include <ostream>

#include "ImageTool/CatCommand.h"
#include "ImageTool/ExtractCommand.h"
#include "ImageTool/ExtractTreeCommand.h"
#include "ImageTool/HashCommand.h"
#include "ImageTool/ImageToolArguments.h"
#include "ImageTool/ImageToolHelp.h"
#include "ImageTool/ImageToolLines.h"
#include "ImageTool/ListCommand.h"
#include "ImageTool/MergeApplyCommand.h"
#include "ImageTool/MergePlanCommand.h"
#include "ImageTool/PartitionsCommand.h"
#include "Path.h"
#include "Sources/DiskImage.h"

namespace RetroManager
{

int ImageToolRunner::Run(std::span<const std::string> arguments, ImageToolContext& context)
{
    const std::expected<ImageToolOptions, GenericData::Error> parsed = ImageToolArguments::Parse(arguments);
    if (!parsed)
    {
        // With no command at all the usage text goes to standard error; the exit code is 2 either way.
        JsonLine line;
        line.Add("error", parsed.error().Message()).Add("code", 2);
        line.Write(context.out);
        const std::lock_guard<std::mutex> lock(context.errMutex);
        context.err << "RetroImageTool: " << parsed.error().Message() << " (RetroImageTool help shows the usage)\n";
        return 2;
    }
    const ImageToolOptions& options = *parsed;
    context.quiet = options.quiet;

    if (options.command == ImageToolCommand::Help)
    {
        context.out << ImageToolHelp::Text();
        context.out.flush();
        return 0;
    }
    if (options.command == ImageToolCommand::Version)
    {
        JsonLine line;
        line.Add("name", "RetroImageTool").Add("version", ImageToolHelp::Version);
        line.Write(context.out);
        return 0;
    }
    if (options.command == ImageToolCommand::Partitions)
        return PartitionsCommand::Run(options, context);

    const std::expected<std::unique_ptr<DiskImage>, GenericData::Error> image = DiskImage::Open(GenericData::Path::FromUtf8(options.image));
    if (!image)
    {
        const std::string message = image.error().ToString();
        if (options.command == ImageToolCommand::Cat)
        {
            const std::lock_guard<std::mutex> lock(context.errMutex);
            ImageToolLines::WriteFailure(context.err, options.image, message);
        }
        else
            ImageToolLines::WriteFailure(context.out, options.image, message);
        const std::lock_guard<std::mutex> lock(context.errMutex);
        context.err << "RetroImageTool: cannot read the image: " << message << '\n';
        return 3;
    }

    switch (options.command)
    {
    case ImageToolCommand::List: return ListCommand::Run(options, context, **image);
    case ImageToolCommand::Hash: return HashCommand::Run(options, context, **image);
    case ImageToolCommand::Cat: return CatCommand::Run(options, context, **image);
    case ImageToolCommand::Extract: return ExtractCommand::Run(options, context, **image);
    case ImageToolCommand::ExtractTree: return ExtractTreeCommand::Run(options, context, **image);
    case ImageToolCommand::MergePlan: return MergePlanCommand::Run(options, context, **image);
    case ImageToolCommand::MergeApply: return MergeApplyCommand::Run(options, context, **image);
    default: return 2;
    }
}

} // namespace RetroManager
