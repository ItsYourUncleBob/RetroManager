#include "Import/RomScanner.h"

#include <algorithm>
#include <format>
#include <set>
#include <string>
#include <unordered_set>

#include "Import/FolderSkipList.h"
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

// The last extension with its dot, lower case ("" when there is none; a leading dot is a hidden name, not an extension).
std::string ExtensionOf(std::string_view name)
{
    const std::size_t dot = name.find_last_of('.');
    if (dot == std::string_view::npos || dot == 0)
        return {};
    return StringUtil::ToLowerAscii(name.substr(dot));
}

// Predicate: the candidate's share path is in the set of lower-case hidden paths.
struct IsHidden
{
    const std::unordered_set<std::string>& hidden;
    bool operator()(const RomCandidate& rom) const { return hidden.contains(StringUtil::ToLowerAscii(rom.sharePath)); }
};

// Order: relative path without regard to case, then as written.
struct ByRelativePath
{
    bool operator()(const RomCandidate& a, const RomCandidate& b) const
    {
        const std::string la = StringUtil::ToLowerAscii(a.relativePath);
        const std::string lb = StringUtil::ToLowerAscii(b.relativePath);
        return la != lb ? la < lb : a.relativePath < b.relativePath;
    }
};

// One scan: the state of the walk.
class Walk
{
public:
    Walk(const FileSource& source, const RetroSystemInfo& system, const RomScanOptions& options, const std::atomic<bool>* cancel, RomScanResult& result)
        : m_source(source), m_options(options), m_cancel(cancel), m_result(result), m_extensions(system.extensions.begin(), system.extensions.end())
    {
    }

    std::expected<void, Error> Run()
    {
        if (std::expected<void, Error> walked = Visit(m_result.systemDirectory, 0); !walked)
            return walked;
        return HidePlaylistMembers();
    }

private:
    std::expected<void, Error> Visit(const std::string& directory, int depth)
    {
        if (m_cancel != nullptr && m_cancel->load())
            return std::unexpected(Error(std::format("scanning '{}' was cancelled", m_result.systemDirectory)));
        std::expected<std::vector<FileEntry>, Error> entries = m_source.ListDirectory(directory);
        if (!entries)
        {
            // The system folder itself must be readable; below it a failure is a warning.
            if (depth == 0)
                return std::unexpected(entries.error());
            m_result.warnings.push_back(std::format("could not list '{}': {}", directory, entries.error().ToString()));
            return {};
        }
        for (const FileEntry& entry : *entries)
        {
            if (entry.kind == FileKind::Directory)
            {
                if (entry.isSymlink || depth >= m_options.maxDepth || FolderSkipList::IsSkippedFolder(entry.name))
                    continue;
                if (std::expected<void, Error> sub = Visit(SharePath::Join(directory, entry.name), depth + 1); !sub)
                    return sub;
            }
            else if (entry.kind == FileKind::File)
            {
                if (!FolderSkipList::IsSkippedFile(entry.name))
                    AddFile(directory, entry);
            }
        }
        return {};
    }

    void AddFile(const std::string& directory, const FileEntry& entry)
    {
        const std::string extension = ExtensionOf(entry.name);
        if (!m_extensions.contains(extension))
            return;
        RomCandidate rom;
        rom.sharePath = SharePath::Join(directory, entry.name);
        rom.relativePath = rom.sharePath.substr(m_result.systemDirectory.size() == 1 ? 1 : m_result.systemDirectory.size() + 1);
        rom.size = entry.size;
        rom.modifiedTime = entry.modifiedTime;
        rom.defaultName = RomScanner::DefaultNameOf(entry.name);
        if (extension == ".m3u" || extension == ".cue")
            m_playlists.push_back(m_result.roms.size());
        m_result.roms.push_back(std::move(rom));
    }

    // Reads each candidate .m3u and .cue and removes the candidates they name.
    std::expected<void, Error> HidePlaylistMembers()
    {
        std::unordered_set<std::string> hidden;
        for (const std::size_t index : m_playlists)
        {
            if (m_cancel != nullptr && m_cancel->load())
                return std::unexpected(Error(std::format("scanning '{}' was cancelled", m_result.systemDirectory)));
            const RomCandidate& playlist = m_result.roms[index];
            const std::expected<std::vector<std::byte>, Error> bytes = m_source.ReadFile(playlist.sharePath, MaxPlaylistBytes);
            if (!bytes)
            {
                m_result.warnings.push_back(std::format("could not read '{}': {}", playlist.sharePath, bytes.error().ToString()));
                continue;
            }
            const std::string_view text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
            const bool isM3u = ExtensionOf(playlist.sharePath) == ".m3u";
            const std::vector<std::string> names = isM3u ? PlaylistParser::ParseM3u(text) : PlaylistParser::ParseCue(text);
            const std::string directory = SharePath::Parent(playlist.sharePath);
            for (const std::string& name : names)
                hidden.insert(StringUtil::ToLowerAscii(SharePath::Join(directory, name)));
        }
        if (hidden.empty())
            return {};
        const std::size_t before = m_result.roms.size();
        std::erase_if(m_result.roms, IsHidden{hidden});
        m_result.hiddenByPlaylist = before - m_result.roms.size();
        return {};
    }

    const FileSource& m_source;
    const RomScanOptions& m_options;
    const std::atomic<bool>* m_cancel;
    RomScanResult& m_result;
    std::unordered_set<std::string> m_extensions;
    // Indexes into m_result.roms of the candidate playlists, valid until HidePlaylistMembers removes entries.
    std::vector<std::size_t> m_playlists;
};

} // namespace

std::string RomScanner::DefaultNameOf(std::string_view fileName)
{
    const std::size_t dot = fileName.find_last_of('.');
    if (dot == std::string_view::npos || dot == 0)
        return std::string(fileName);
    return std::string(fileName.substr(0, dot));
}

std::string RomScanner::DefaultNameOfRomPath(std::string_view romPath)
{
    const std::size_t slash = romPath.find_last_of("/\\");
    return DefaultNameOf(slash == std::string_view::npos ? romPath : romPath.substr(slash + 1));
}

std::expected<RomScanResult, Error> RomScanner::Scan(const FileSource& source, const RetroSystemInfo& system, const SystemFolderMap& folders,
                                                     const RomScanOptions& options, const std::atomic<bool>* cancel)
{
    RomScanResult result;
    result.systemDirectory = folders.DirectoryFor(source, system.id);

    const std::expected<FileEntry, Error> directory = source.Stat(result.systemDirectory);
    if (!directory)
        {
        Error error = directory.error();
        return std::unexpected(error.WithContext(std::format("looking for the folder of '{}'", system.id)));
    }
    if (directory->kind != FileKind::Directory)
        return result;
    result.directoryExists = true;

    const std::string gameList = SharePath::Join(result.systemDirectory, "gamelist.xml");
    if (source.IsFile(gameList))
    {
        result.hasGameList = true;
        result.gameListPath = gameList;
        if (!options.scanWhenGameListExists)
            return result;
    }

    Walk walk(source, system, options, cancel, result);
    if (std::expected<void, Error> walked = walk.Run(); !walked)
        return std::unexpected(walked.error());

    std::ranges::sort(result.roms, ByRelativePath());
    return result;
}

} // namespace RetroManager
