#include "ImageTool/ExtractTreeCommand.h"

#include "ImageTool/ExtractSession.h"
#include "ImageTool/ImageToolLines.h"
#include "ImageTool/ImageToolProgress.h"
#include "ImageTool/ShareArgument.h"
#include "ImageTool/TreeWalker.h"
#include "Path.h"
#include "Sources/SharePath.h"

namespace RetroManager
{

namespace
{

// A file found below the folder.
struct TreeFile
{
    std::string path;
    std::string relativePath;
};

} // namespace

int ExtractTreeCommand::Run(const ImageToolOptions& options, ImageToolContext& context, const DiskImage& image)
{
    const std::string root = ShareArgument::Normalize(options.paths.front());
    const std::expected<FileEntry, GenericData::Error> rootEntry = image.Stat(root);
    if (!rootEntry || rootEntry->kind != FileKind::Directory)
    {
        ImageToolLines::WriteFailure(context.out, root, !rootEntry ? rootEntry.error().ToString() : rootEntry->kind == FileKind::Missing ? "does not exist in the image" : "is not a folder (use extract for a file)");
        return 1;
    }
    // The structure is kept from the folder's own name down.
    const std::string folderName = SharePath::FileName(root);

    // The tree is walked first, so that the progress knows its totals.
    std::vector<TreeFile> files;
    std::vector<TreeWalkItem> problems;
    std::uint64_t totalBytes = 0;
    TreeWalker walker(image, root, true, PathFilter(options.include, options.exclude));
    TreeWalkItem item;
    while (walker.Next(item))
    {
        if (context.Cancelled())
            break;
        if (item.failed)
            problems.push_back(item);
        else if (item.entry.kind == FileKind::File)
        {
            // A link to a file is extracted as that file under the link's name.
            totalBytes += item.entry.size;
            files.push_back({item.path, item.relativePath});
        }
        else if (item.entry.kind != FileKind::Directory || item.entry.isSymlink)
            problems.push_back(item);
    }

    ImageToolProgress progress(context, files.size(), totalBytes);
    ExtractSession session(context, image, image.ImagePath(), GenericData::Path::FromUtf8(options.to), progress, "extract-tree");
    for (const TreeWalkItem& problem : problems)
    {
        if (problem.failed)
            session.Fail(problem.path, problem.error);
        else if (problem.entry.kind == FileKind::Directory)
            session.Skip(problem.path, "a link to a folder is not followed");
        else if (problem.entry.kind == FileKind::Missing)
            session.Skip(problem.path, "a link that leads nowhere");
        else
            session.Skip(problem.path, "not a regular file");
    }
    for (const TreeFile& file : files)
    {
        std::vector<std::string> parts;
        if (!folderName.empty())
            parts.push_back(folderName);
        for (const std::string& part : SharePath::Split(file.relativePath))
            parts.push_back(part);
        if (!session.ExtractFile(file.path, parts))
            break;
    }
    return session.Finish();
}

} // namespace RetroManager
