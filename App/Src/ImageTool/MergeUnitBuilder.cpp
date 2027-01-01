#include "ImageTool/MergeUnitBuilder.h"

#include <algorithm>
#include <format>
#include <unordered_set>

#include "ImageTool/TreeWalker.h"
#include "Import/PlaylistParser.h"
#include "Sources/SharePath.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::StringUtil;

namespace
{

constexpr std::uint64_t MaxPlaylistBytes = 4ull * 1024 * 1024;

// The unit being collected.
struct Collector
{
    const FileSource& source;
    std::string below;
    MergeUnit unit;
    std::unordered_set<std::string> seen;

    bool Add(const std::string& path)
    {
        if (!seen.insert(path).second)
            return false;
        const std::expected<FileEntry, Error> entry = path.starts_with(below) ? source.Stat(path) : FileEntry();
        if (!entry || entry->kind != FileKind::File)
        {
            unit.missing.push_back(path);
            return false;
        }
        unit.files.push_back(MergeUnitFile{path, entry->size});
        return true;
    }

    std::expected<void, Error> AddFolder(const std::string& folder)
    {
        TreeWalker walker(source, folder, true, PathFilter());
        TreeWalkItem item;
        while (walker.Next(item))
        {
            if (item.failed)
                return std::unexpected(Error(std::format("'{}': {}", item.path, item.error)));
            if (item.entry.kind == FileKind::File)
                Add(item.path);
            else if (item.entry.kind != FileKind::Directory || item.entry.isSymlink)
                unit.missing.push_back(item.path);
        }
        return {};
    }
};

bool IsPlaylist(const std::string& lower)
{
    return lower.ends_with(".m3u") || lower.ends_with(".cue") || lower.ends_with(".gdi");
}

} // namespace

std::expected<MergeUnit, Error> MergeUnitBuilder::Build(const FileSource& source, std::string_view systemDirectory, const std::string& root)
{
    Collector collector{source, std::string(systemDirectory) + "/", {}, {}};
    collector.unit.root = root;
    if (!root.starts_with(collector.below))
        return std::unexpected(Error(std::format("'{}' is not in '{}'", root, systemDirectory)));
    const std::expected<FileEntry, Error> entry = source.Stat(root);
    if (!entry)
        return std::unexpected(entry.error());
    if (entry->kind == FileKind::Directory && !entry->isSymlink)
    {
        collector.unit.folder = true;
        if (std::expected<void, Error> added = collector.AddFolder(root); !added)
            return std::unexpected(added.error());
        return std::move(collector.unit);
    }
    if (entry->kind != FileKind::File)
        return std::unexpected(Error(std::format("'{}' is not a file in the image", root)));
    collector.Add(root);

    // Every playlist of the unit is read; those it names are read when their turn comes.
    for (std::size_t i = 0; i < collector.unit.files.size(); ++i)
    {
        const std::string path = collector.unit.files[i].path;
        const std::string lower = StringUtil::ToLowerAscii(path);
        if (!IsPlaylist(lower))
            continue;
        const std::expected<std::vector<std::byte>, Error> bytes = source.ReadFile(path, MaxPlaylistBytes);
        if (!bytes)
            return std::unexpected(Error(bytes.error()).WithContext(std::format("reading '{}'", path)));
        const std::string_view text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
        const std::vector<std::string> names = lower.ends_with(".m3u")   ? PlaylistParser::ParseM3u(text)
                                               : lower.ends_with(".gdi") ? PlaylistParser::ParseGdi(text)
                                                                         : PlaylistParser::ParseCue(text);
        for (std::string name : names)
        {
            std::ranges::replace(name, '\\', '/');
            // An absolute name points outside the system folder.
            collector.Add(name.starts_with('/') ? name : SharePath::Join(SharePath::Parent(path), name));
        }
    }

    const std::string lower = StringUtil::ToLowerAscii(root);
    if (lower.ends_with(".scummvm") || lower.ends_with(".svm"))
    {
        const std::string parent = SharePath::Parent(root);
        const std::string name = SharePath::FileName(root);
        const std::string beside = SharePath::Join(parent, name.substr(0, name.rfind('.')));
        if (source.IsDirectory(beside))
        {
            if (std::expected<void, Error> added = collector.AddFolder(beside); !added)
                return std::unexpected(added.error());
        }
        else if (parent != systemDirectory)
        {
            if (std::expected<void, Error> added = collector.AddFolder(parent); !added)
                return std::unexpected(added.error());
        }
        else
            collector.unit.noGameFolder = true;
    }
    return std::move(collector.unit);
}

} // namespace RetroManager
