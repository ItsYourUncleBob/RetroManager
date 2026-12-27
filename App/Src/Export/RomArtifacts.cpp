#include "Export/RomArtifacts.h"

#include <algorithm>
#include <format>
#include <set>

#include "Export/ExportPathRules.h"
#include "Import/PlaylistParser.h"
#include "Sources/SharePath.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::StringUtil;

namespace
{

std::string LowerAscii(std::string_view text)
{
    return ExportPathRules::CaseKey(text);
}

// "a/b.sfc" gives "b" ("b.tar.gz" gives "b.tar").
std::string BaseName(std::string_view path)
{
    const std::string name = ExportPathRules::FileName(path);
    const std::size_t dot = name.rfind('.');
    return dot == std::string::npos || dot == 0 ? name : name.substr(0, dot);
}

std::string Extension(std::string_view path)
{
    const std::string name = ExportPathRules::FileName(path);
    const std::size_t dot = name.rfind('.');
    return dot == std::string::npos || dot == 0 ? std::string() : LowerAscii(std::string_view(name).substr(dot + 1));
}

// A name written in a playlist, relative to the playlist's folder, as a path relative to the system folder; empty when it leaves it.
std::string ResolveBelow(std::string_view directory, std::string_view entry)
{
    std::vector<std::string> parts = SharePath::Split(std::string(directory));
    std::size_t start = 0;
    while (start <= entry.size())
    {
        std::size_t end = entry.find('/', start);
        if (end == std::string_view::npos)
            end = entry.size();
        const std::string_view part = entry.substr(start, end - start);
        start = end + 1;
        if (part.empty() || part == ".")
            continue;
        if (part == "..")
        {
            if (parts.empty())
                return {};
            parts.pop_back();
            continue;
        }
        parts.emplace_back(part);
    }
    std::string result;
    for (const std::string& part : parts)
    {
        if (!result.empty())
            result += '/';
        result += part;
    }
    return result;
}

class Collector
{
public:
    Collector(const FileSource& source, const MemFileTree& tree, RomArtifactSet& set) : m_source(source), m_tree(tree), m_set(set) {}

    const MemFileNode* Node(const std::string& path) const { return m_tree.Find(SharePath::Join(m_tree.RootPath(), path)); }
    bool IsFile(const std::string& path) const
    {
        const MemFileNode* node = Node(path);
        return node != nullptr && node->entry.kind == FileKind::File;
    }
    bool IsDirectory(const std::string& path) const
    {
        const MemFileNode* node = Node(path);
        return node != nullptr && node->entry.kind == FileKind::Directory;
    }

    void Add(const std::string& path, bool isDirectory)
    {
        if (path.empty() || !m_seen.insert(path).second)
            return;
        m_set.artifacts.push_back({path, isDirectory});
    }
    void Note(std::string text) { m_set.notes.push_back(std::move(text)); }

    // Reads a small text file from the source.
    std::string ReadText(const std::string& path) const
    {
        const auto bytes = m_source.ReadFile(SharePath::Join(m_tree.RootPath(), path), 4 * 1024 * 1024);
        if (!bytes)
            return {};
        return std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    }

    // Playlist "m3u": the discs. An entry in the playlist's own folder is a file; one in another folder brings that folder.
    void AddPlaylistMembers(const std::string& romRel, const std::vector<std::string>& entries)
    {
        const std::string directory = ExportPathRules::Parent(romRel);
        for (const std::string& entry : entries)
        {
            const std::string resolved = ResolveBelow(directory, entry);
            if (resolved.empty())
            {
                Note(std::format("'{}' names '{}', which is outside the system's folder; left out", romRel, entry));
                continue;
            }
            const std::string entryDirectory = ExportPathRules::Parent(resolved);
            // A folder that is the system's folder, the playlist's folder or one above it is never copied whole.
            const bool wholeFolder = !entryDirectory.empty() && entryDirectory != directory && !directory.starts_with(entryDirectory + "/") && IsDirectory(entryDirectory);
            if (wholeFolder)
            {
                Add(entryDirectory, true);
                continue;
            }
            if (!IsFile(resolved) && !IsDirectory(resolved))
            {
                Note(std::format("'{}' names '{}', which is not in the source; left out", romRel, entry));
                continue;
            }
            Add(resolved, IsDirectory(resolved));
        }
    }

    // Tracks of a cue sheet or gdi: files in the sheet's folder.
    void AddTracks(const std::string& romRel, const std::vector<std::string>& names)
    {
        const std::string directory = ExportPathRules::Parent(romRel);
        for (std::string name : names)
        {
            for (char& c : name)
            {
                if (c == '\\')
                    c = '/';
            }
            const std::string resolved = ResolveBelow(directory, name);
            if (resolved.empty())
            {
                Note(std::format("'{}' names '{}', which is outside the system's folder; left out", romRel, name));
                continue;
            }
            if (!IsFile(resolved))
            {
                Note(std::format("'{}' names '{}', which is not in the source; left out", romRel, name));
                continue;
            }
            Add(resolved, false);
        }
    }

private:
    const FileSource& m_source;
    const MemFileTree& m_tree;
    RomArtifactSet& m_set;
    std::set<std::string> m_seen;
};

} // namespace

std::string RomArtifacts::CleanGameListPath(std::string_view text)
{
    // The import reads "/x" like "./x" (a leading separator is dropped), and a backslash is a separator.
    while (!text.empty() && (text.front() == '/' || text.front() == '\\'))
        text.remove_prefix(1);
    return ExportPathRules::CleanRelative(text, true).value_or(std::string());
}

RomArtifactSet RomArtifacts::Collect(std::string_view systemFolder, std::string_view romPath, const FileSource& source, const MemFileTree& tree)
{
    RomArtifactSet set;
    const std::string romRel = CleanGameListPath(romPath);
    if (romRel.empty())
        return set;
    Collector collector(source, tree, set);
    const bool isFile = collector.IsFile(romRel);
    const bool isDirectory = collector.IsDirectory(romRel);
    if (!isFile && !isDirectory)
        return set;
    set.found = true;
    set.primaryPath = romRel;
    const std::string extension = Extension(romRel);
    const std::string base = BaseName(romRel);
    const std::string parent = ExportPathRules::Parent(romRel);

    if (systemFolder == "daphne")
    {
        collector.Add(romRel, isDirectory);
        const std::string zip = "roms/" + base + ".zip";
        if (collector.IsFile(zip))
            collector.Add(zip, false);
        else
            collector.Note(std::format("'{}': the companion '{}' is not in the source", romRel, zip));
        return set;
    }
    if (extension == "scummvm")
    {
        // The id file is only a launcher stub: the folder it is in is the game.
        if (!parent.empty() && collector.IsDirectory(parent))
            collector.Add(parent, true);
        else
            collector.Add(romRel, isDirectory);
        return set;
    }
    if (isDirectory)
    {
        collector.Add(romRel, true);
        return set;
    }
    collector.Add(romRel, false);
    if (extension == "m3u")
    {
        collector.AddPlaylistMembers(romRel, PlaylistParser::ParseM3u(collector.ReadText(romRel)));
        return set;
    }
    if (extension == "cue")
        collector.AddTracks(romRel, PlaylistParser::ParseCue(collector.ReadText(romRel)));
    else if (extension == "gdi")
        collector.AddTracks(romRel, PlaylistParser::ParseGdi(collector.ReadText(romRel)));
    // The companion folder named like the ROM (multi-file systems), as the old exporter had it.
    const std::string companion = ExportPathRules::Join(parent, base);
    if (!base.empty() && companion != romRel && collector.IsDirectory(companion))
        collector.Add(companion, true);
    return set;
}

} // namespace RetroManager
