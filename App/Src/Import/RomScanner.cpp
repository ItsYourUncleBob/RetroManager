#include "Import/RomScanner.h"

#include <algorithm>
#include <format>
#include <set>
#include <string>
#include <unordered_map>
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

// Predicate: the candidate's share path is not in the set of lower-case hidden paths.
struct IsNotHidden
{
    const std::unordered_set<std::string>& hidden;
    bool operator()(const RomCandidate& rom) const { return !hidden.contains(StringUtil::ToLowerAscii(rom.sharePath)); }
};

// A folder that is a game of its own (a Daphne game is a folder "<name>.daphne").
bool IsGameFolder(const std::string& extension)
{
    return extension == ".daphne";
}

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
        return ReadPlaylists();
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
                if (entry.isSymlink || FolderSkipList::IsSkippedFolder(entry.name))
                    continue;
                if (const std::string extension = ExtensionOf(entry.name); IsGameFolder(extension) && m_extensions.contains(extension))
                {
                    AddCandidate(SharePath::Join(directory, entry.name), entry);
                    continue;
                }
                if (depth >= m_options.maxDepth)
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

    std::string RelativeOf(const std::string& sharePath) const
    {
        return sharePath.substr(m_result.systemDirectory.size() == 1 ? 1 : m_result.systemDirectory.size() + 1);
    }

    void AddFile(const std::string& directory, const FileEntry& entry)
    {
        const std::string extension = ExtensionOf(entry.name);
        const std::string sharePath = SharePath::Join(directory, entry.name);
        m_files.push_back(sharePath);
        // Playlists are read whether or not the system lists their type.
        if (extension == ".m3u" || extension == ".cue" || extension == ".gdi")
            m_playlists.push_back(Playlist{sharePath, extension, entry, m_extensions.contains(extension), {}});
        if (m_extensions.contains(extension))
            AddCandidate(sharePath, entry);
    }

    void AddCandidate(const std::string& sharePath, const FileEntry& entry)
    {
        RomCandidate rom;
        rom.sharePath = sharePath;
        rom.relativePath = RelativeOf(sharePath);
        rom.size = entry.size;
        rom.modifiedTime = entry.modifiedTime;
        rom.defaultName = RomScanner::DefaultNameOf(entry.name);
        m_result.roms.push_back(std::move(rom));
    }

    // A playlist file found by the walk and what it names (share paths).
    struct Playlist
    {
        std::string sharePath;
        std::string extension;
        FileEntry entry;
        bool isCandidate = false;
        std::vector<std::string> members;
    };

    // Reads each .m3u, .cue and .gdi, makes those candidates that stand for candidates, moves the named candidates to `parts`, and records
    // who names what.
    std::expected<void, Error> ReadPlaylists()
    {
        for (Playlist& playlist : m_playlists)
        {
            if (m_cancel != nullptr && m_cancel->load())
                return std::unexpected(Error(std::format("scanning '{}' was cancelled", m_result.systemDirectory)));
            const std::expected<std::vector<std::byte>, Error> bytes = m_source.ReadFile(playlist.sharePath, MaxPlaylistBytes);
            if (!bytes)
            {
                m_result.warnings.push_back(std::format("could not read '{}': {}", playlist.sharePath, bytes.error().ToString()));
                continue;
            }
            const std::string_view text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
            const std::vector<std::string> names = playlist.extension == ".m3u"   ? PlaylistParser::ParseM3u(text)
                                                   : playlist.extension == ".gdi" ? PlaylistParser::ParseGdi(text)
                                                                                  : PlaylistParser::ParseCue(text);
            const std::string directory = SharePath::Parent(playlist.sharePath);
            const std::string self = StringUtil::ToLowerAscii(playlist.sharePath);
            for (const std::string& name : names)
            {
                std::string member = SharePath::Join(directory, name);
                if (StringUtil::ToLowerAscii(member) != self)
                    playlist.members.push_back(std::move(member));
            }
        }
        if (m_playlists.empty())
            return {};
        AddPlaylistCandidates();
        HideMembers();
        LinkMembers();
        return {};
    }

    // A playlist of a type the system does not list is a candidate when it names a candidate: else its game would be lost with its
    // members. Track lists first, since an .m3u may name them.
    void AddPlaylistCandidates()
    {
        std::unordered_set<std::string> candidates;
        for (const RomCandidate& rom : m_result.roms)
            candidates.insert(StringUtil::ToLowerAscii(rom.sharePath));
        for (const bool m3u : {false, true})
        {
            for (Playlist& playlist : m_playlists)
            {
                if (playlist.isCandidate || (playlist.extension == ".m3u") != m3u)
                    continue;
                for (const std::string& member : playlist.members)
                {
                    if (!candidates.contains(StringUtil::ToLowerAscii(member)))
                        continue;
                    playlist.isCandidate = true;
                    candidates.insert(StringUtil::ToLowerAscii(playlist.sharePath));
                    AddCandidate(playlist.sharePath, playlist.entry);
                    break;
                }
            }
        }
    }

    void HideMembers()
    {
        std::unordered_set<std::string> hidden;
        for (const Playlist& playlist : m_playlists)
        {
            if (!playlist.isCandidate)
                continue;
            for (const std::string& member : playlist.members)
                hidden.insert(StringUtil::ToLowerAscii(member));
        }
        if (hidden.empty())
            return;
        const auto firstHidden = std::stable_partition(m_result.roms.begin(), m_result.roms.end(), IsNotHidden{hidden});
        m_result.parts.assign(std::make_move_iterator(firstHidden), std::make_move_iterator(m_result.roms.end()));
        m_result.roms.erase(firstHidden, m_result.roms.end());
        m_result.hiddenByPlaylist = m_result.parts.size();
    }

    // A name is the file of exactly that spelling; else every file that differs only in case; else the name as written.
    void LinkMembers()
    {
        std::unordered_multimap<std::string, const std::string*> byLower;
        std::unordered_set<std::string> exact(m_files.begin(), m_files.end());
        byLower.reserve(m_files.size());
        for (const std::string& file : m_files)
            byLower.emplace(StringUtil::ToLowerAscii(file), &file);
        const std::string prefix = SharePath::Join(m_result.systemDirectory, "");
        const std::string below = prefix == "/" ? prefix : prefix + "/";
        for (const Playlist& playlist : m_playlists)
        {
            const std::string list = RelativeOf(playlist.sharePath);
            for (const std::string& member : playlist.members)
            {
                if (!member.starts_with(below))
                    continue; // outside the system's folder
                const auto [first, last] = byLower.equal_range(StringUtil::ToLowerAscii(member));
                if (exact.contains(member) || first == last)
                    m_result.playlistLinks.push_back(RomPlaylistLink{RelativeOf(member), list});
                else
                {
                    for (auto it = first; it != last; ++it)
                        m_result.playlistLinks.push_back(RomPlaylistLink{RelativeOf(*it->second), list});
                }
            }
        }
    }

    const FileSource& m_source;
    const RomScanOptions& m_options;
    const std::atomic<bool>* m_cancel;
    RomScanResult& m_result;
    std::unordered_set<std::string> m_extensions;
    std::vector<Playlist> m_playlists;
    // The share paths of every file walked.
    std::vector<std::string> m_files;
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
    std::ranges::sort(result.parts, ByRelativePath());
    return result;
}

} // namespace RetroManager
