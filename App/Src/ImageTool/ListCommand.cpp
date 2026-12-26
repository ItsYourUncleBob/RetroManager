#include "ImageTool/ListCommand.h"

#include <chrono>

#include "ImageTool/ImageToolLines.h"
#include "ImageTool/JsonLine.h"
#include "ImageTool/ShareArgument.h"
#include "ImageTool/TreeWalker.h"

namespace RetroManager
{

namespace
{

const char* ResolvesText(const FileEntry& entry)
{
    switch (entry.linkState)
    {
    case LinkState::Loop: return "loop";
    case LinkState::TooDeep: return "too-deep";
    case LinkState::Broken: return "broken";
    default: break;
    }
    switch (entry.kind)
    {
    case FileKind::File: return "file";
    case FileKind::Directory: return "dir";
    case FileKind::Other: return "other";
    default: return "broken";
    }
}

} // namespace

int ListCommand::Run(const ImageToolOptions& options, ImageToolContext& context, const FileSource& source)
{
    const auto start = std::chrono::steady_clock::now();
    const std::string root = ShareArgument::Normalize(options.paths.front());
    std::uint64_t files = 0;
    std::uint64_t dirs = 0;
    std::uint64_t links = 0;
    std::uint64_t bytes = 0;
    std::uint64_t failures = 0;
    bool cancelled = false;

    const std::expected<FileEntry, GenericData::Error> rootEntry = source.Stat(root);
    if (!rootEntry)
    {
        ImageToolLines::WriteFailure(context.out, root, rootEntry.error().ToString());
        ++failures;
    }
    else if (rootEntry->kind == FileKind::Missing)
    {
        ImageToolLines::WriteFailure(context.out, root, "does not exist in the image");
        ++failures;
    }
    else if (rootEntry->kind != FileKind::Directory)
    {
        // Listing a file gives that file.
        JsonLine line;
        line.Add("path", root).Add("type", rootEntry->isSymlink ? "link" : "file").Add("size", rootEntry->size);
        if (rootEntry->modifiedTime != 0)
            line.Add("modified", rootEntry->modifiedTime);
        line.Write(context.out);
        ++files;
        bytes += rootEntry->size;
    }
    else
    {
        TreeWalker walker(source, root, options.recursive, PathFilter(options.include, options.exclude));
        TreeWalkItem item;
        while (walker.Next(item))
        {
            if (context.Cancelled())
            {
                cancelled = true;
                break;
            }
            if (item.failed)
            {
                ImageToolLines::WriteFailure(context.out, item.path, item.error);
                ++failures;
                continue;
            }
            const FileEntry& entry = item.entry;
            JsonLine line;
            line.Add("path", item.path);
            if (entry.isSymlink)
            {
                line.Add("type", "link").Add("size", entry.size);
                if (!entry.linkTarget.empty())
                    line.Add("target", entry.linkTarget);
                line.Add("resolves", ResolvesText(entry));
                ++links;
            }
            else if (entry.kind == FileKind::Directory)
            {
                line.Add("type", "dir");
                ++dirs;
            }
            else
            {
                line.Add("type", entry.kind == FileKind::File ? "file" : "other").Add("size", entry.size);
                ++files;
                bytes += entry.size;
            }
            if (entry.modifiedTime != 0)
                line.Add("modified", entry.modifiedTime);
            line.Write(context.out);
        }
    }

    JsonLine counts;
    counts.Add("command", "list")
        .Add("path", root)
        .Add("files", files)
        .Add("dirs", dirs)
        .Add("links", links)
        .Add("bytes", bytes)
        .Add("failures", failures)
        .AddBool("cancelled", cancelled)
        .AddSeconds("elapsedSeconds", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    ImageToolLines::WriteSummary(context.out, counts);
    return failures != 0 || cancelled ? 1 : 0;
}

} // namespace RetroManager
