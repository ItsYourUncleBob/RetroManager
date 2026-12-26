#include "ImageTool/PartitionsCommand.h"

#include <chrono>
#include <ostream>

#include "ImageTool/ImageToolLines.h"
#include "ImageTool/JsonLine.h"
#include "Path.h"
#include "Sources/DiskImage.h"
#include "Sources/GptTable.h"
#include "Sources/ImageFile.h"

namespace RetroManager
{

namespace
{

int Unreadable(const ImageToolOptions& options, ImageToolContext& context, const std::string& message)
{
    ImageToolLines::WriteFailure(context.out, options.image, message);
    const std::lock_guard<std::mutex> lock(context.errMutex);
    context.err << "RetroImageTool: cannot read the image: " << message << '\n';
    return 3;
}

} // namespace

int PartitionsCommand::Run(const ImageToolOptions& options, ImageToolContext& context)
{
    const auto start = std::chrono::steady_clock::now();
    const std::filesystem::path imagePath = GenericData::Path::FromUtf8(options.image);
    const auto file = ImageFile::Open(imagePath);
    if (!file)
    {
        return Unreadable(options, context, file.error().ToString());
    }
    const auto gpt = GptTable::Read(**file);
    if (!gpt)
    {
        return Unreadable(options, context, gpt.error().ToString());
    }

    // Opening the image as a whole says whether the SHARE partition's file system is one that can be read.
    const auto disk = DiskImage::Open(imagePath);
    const GptPartition* share = gpt->SharePartition();
    const GptPartition* boot = gpt->BootPartition();
    for (const GptPartition& partition : gpt->Partitions())
    {
        JsonLine line;
        line.Add("index", static_cast<std::int64_t>(partition.slot))
            .Add("name", partition.name)
            .Add("typeGuid", partition.typeGuid.ToString())
            .Add("partitionGuid", partition.partitionGuid.ToString())
            .Add("startLba", partition.startLba)
            .Add("start", partition.ByteOffset())
            .Add("size", partition.ByteLength());
        if (&partition == share)
        {
            line.Add("role", "share");
            if (disk)
                line.Add("fileSystem", "ext4");
            else
                line.Add("fileSystemProblem", disk.error().ToString());
        }
        else if (&partition == boot)
            line.Add("role", "boot").Add("fileSystem", "fat32 (by partition type, not read)");
        else
            line.Add("role", "other");
        line.Write(context.out);
    }

    JsonLine counts;
    counts.Add("command", "partitions")
        .Add("partitions", static_cast<std::int64_t>(gpt->Partitions().size()))
        .Add("imageSize", (*file)->Size())
        .AddBool("usedBackupTable", gpt->UsedBackup())
        .AddBool("shareReadable", disk.has_value())
        .Add("failures", 0)
        .AddSeconds("elapsedSeconds", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    ImageToolLines::WriteSummary(context.out, counts);
    return 0;
}

} // namespace RetroManager
