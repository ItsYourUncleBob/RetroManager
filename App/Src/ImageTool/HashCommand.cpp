#include "ImageTool/HashCommand.h"

#include <chrono>

#include "Hashing/RomHasher.h"
#include "ImageTool/ImageToolLines.h"
#include "ImageTool/ImageToolProgress.h"
#include "ImageTool/JsonLine.h"
#include "ImageTool/PathInput.h"
#include "Sources/SharePath.h"

namespace RetroManager
{

int HashCommand::Run(const ImageToolOptions& options, ImageToolContext& context, const FileSource& source)
{
    const auto start = std::chrono::steady_clock::now();
    const std::expected<std::vector<std::string>, GenericData::Error> paths = PathInput::Collect(options, context);
    if (!paths)
    {
        ImageToolLines::WriteFailure(context.out, options.fromListFile, paths.error().ToString());
        return 2;
    }

    std::uint64_t totalBytes = 0;
    for (const std::string& path : *paths)
    {
        const std::expected<FileEntry, GenericData::Error> entry = source.Stat(path);
        if (entry && entry->kind == FileKind::File)
            totalBytes += entry->size;
    }
    ImageToolProgress progress(context, paths->size(), totalBytes);

    std::uint64_t files = 0;
    std::uint64_t bytes = 0;
    std::uint64_t failures = 0;
    bool cancelled = false;
    for (const std::string& path : *paths)
    {
        if (context.Cancelled())
        {
            cancelled = true;
            break;
        }
        std::expected<std::unique_ptr<GenericData::IReadSource>, GenericData::Error> file = source.OpenFile(path);
        if (!file)
        {
            ImageToolLines::WriteFailure(context.out, path, file.error().ToString());
            ++failures;
            progress.FileDone();
            continue;
        }
        RomHashOptions hashOptions;
        hashOptions.cancel = context.cancel;
        hashOptions.bytesDone = progress.BytesCounter();
        // The file name only decides the zip rule: an empty name hashes the file itself.
        const std::expected<RomHashResult, GenericData::Error> result = RomHasher::Hash(**file, options.raw ? std::string_view() : SharePath::FileName(path), hashOptions);
        if (!result)
        {
            if (context.Cancelled())
            {
                cancelled = true;
                break;
            }
            ImageToolLines::WriteFailure(context.out, path, result.error().ToString());
            ++failures;
            progress.FileDone();
            continue;
        }
        JsonLine line;
        line.Add("path", path).Add("size", result->fileSize);
        line.Add("crc32", result->hashes.crc32).Add("md5", result->hashes.md5).Add("sha1", result->hashes.sha1);
        const bool zipEntry = result->hashed == RomHashedPart::ZipEntry;
        line.Add("hashed", zipEntry ? "zip-entry" : "file");
        if (zipEntry)
            line.Add("entry", result->entryName).Add("entrySize", result->hashes.size);
        if (!result->problem.empty())
            line.Add("problem", result->problem);
        line.Write(context.out);
        ++files;
        bytes += result->fileSize;
        progress.FileDone();
    }

    JsonLine counts;
    counts.Add("command", "hash")
        .Add("files", files)
        .Add("bytes", bytes)
        .Add("failures", failures)
        .AddBool("cancelled", cancelled)
        .AddSeconds("elapsedSeconds", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    ImageToolLines::WriteSummary(context.out, counts);
    return failures != 0 || cancelled ? 1 : 0;
}

} // namespace RetroManager
