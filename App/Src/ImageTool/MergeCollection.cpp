#include "ImageTool/MergeCollection.h"

#include <algorithm>
#include <format>
#include <unordered_set>

#include "GameLists/GameListReader.h"
#include "ImageTool/MergeHash.h"
#include "ImageTool/TreeWalker.h"
#include "Import/FolderSkipList.h"
#include "Import/ImportScanMerge.h"
#include "Import/RomScanner.h"
#include "Sources/SharePath.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::StringUtil;

void MergeCollection::AddTitle(std::string_view name, const std::string& path)
{
    const std::string stem = RomScanner::DefaultNameOf(SharePath::FileName(path));
    m_titles.Add(stem, stem, path);
    if (!name.empty() && name != stem)
        m_titles.Add(name, stem, path);
}

void MergeCollection::AddGame(const MergeOfficialList& official, const std::string& path, const GenericData::HashResult* content)
{
    if (official.IsEmpty())
        return;
    const MergeOfficialTitle* title = content != nullptr ? official.FindContent(*content) : nullptr;
    if (title == nullptr)
        title = official.FindOriginal(RomScanner::DefaultNameOf(SharePath::FileName(path)));
    if (title != nullptr)
        m_games.emplace(StringUtil::ToLowerAscii(title->Game()), path);
}

std::optional<std::string> MergeCollection::FindGame(const std::string& game) const
{
    const auto found = m_games.find(StringUtil::ToLowerAscii(game));
    if (found == m_games.end())
        return std::nullopt;
    return found->second;
}

std::vector<std::string> MergeCollection::Load(const FileSource& folder, const RetroSystemInfo& system, const MergeOfficialList& official)
{
    std::vector<std::string> problems;
    const std::string directory = folder.SystemDirectory(system.id);
    std::unordered_set<std::string> listed;
    const std::string list = SharePath::Join(directory, "gamelist.xml");
    if (folder.IsFile(list))
    {
        const std::expected<GameListResult, GenericData::Error> read = GameListReader::Load(folder, list);
        if (!read)
            problems.push_back(std::format("the collection's game list cannot be read, its checksums are not known: {}", read.error().ToString()));
        else
        {
            for (const GameListEntry& entry : read->list.games)
            {
                const std::string key = ImportScanMerge::CoverKey(entry.romPath);
                const std::string path = SharePath::Join(directory, key);
                // An entry whose file is gone says nothing about what the collection has.
                if (key.empty() || !path.starts_with(directory + "/") || !folder.Exists(path))
                    continue;
                listed.insert(StringUtil::ToLowerAscii(path));
                AddTitle(entry.name, path);
                const std::int64_t size = folder.IsFile(path) ? folder.FileSize(path) : 0;
                // Checksums of empty files, of files that only name others and of folders say nothing about which game it is.
                if (!MergeHash::IdentifiesGame(path, static_cast<std::uint64_t>(std::max<std::int64_t>(size, 0))))
                {
                    AddGame(official, path, nullptr);
                    continue;
                }
                if (!entry.md5.empty())
                    m_byMd5.emplace(StringUtil::ToUpperAscii(entry.md5), path);
                else if (!entry.crc32.empty())
                    m_byCrc32.emplace(StringUtil::ToUpperAscii(entry.crc32), path);
                GenericData::HashResult content;
                content.md5 = entry.md5;
                content.crc32 = entry.crc32;
                content.size = static_cast<std::uint64_t>(size);
                AddGame(official, path, &content);
            }
        }
    }

    const std::unordered_set<std::string> extensions(system.extensions.begin(), system.extensions.end());
    // Media folders are not even listed: a collection has many files in them.
    TreeWalker walker(folder, directory, true, PathFilter({}, {"**/media", "**/images", "**/videos", "**/manuals", "**/downloaded_*"}));
    TreeWalkItem item;
    while (walker.Next(item))
    {
        if (item.failed)
        {
            problems.push_back(std::format("cannot list '{}' of the collection: {}", item.path, item.error));
            continue;
        }
        if (item.entry.kind != FileKind::File || FolderSkipList::IsSkippedFile(item.entry.name))
            continue;
        const std::size_t dot = item.entry.name.rfind('.');
        const std::string extension = dot == std::string::npos ? std::string() : StringUtil::ToLowerAscii(item.entry.name.substr(dot));
        if (!extensions.contains(extension) && extension != ".m3u" && extension != ".cue" && extension != ".gdi")
            continue;
        bool media = false;
        const std::vector<std::string> parts = SharePath::Split(item.relativePath);
        for (std::size_t i = 0; i + 1 < parts.size(); ++i)
            media = media || FolderSkipList::IsSkippedFolder(parts[i]);
        if (media)
            continue;
        const bool startFile = system.id == "scummvm" && MergeScummVmId::IsStartFile(item.path);
        if (startFile)
        {
            if (const std::optional<MergeScummVmId> id = MergeScummVmId::Read(folder, item.path))
                m_scummVmIds.Add(*id, item.path);
            // A game is often known by its folder.
            if (const std::string parent = SharePath::Parent(item.path); parent != directory)
            {
                const std::string name = SharePath::FileName(parent);
                m_titles.Add(name, name, item.path);
            }
        }
        if (!listed.contains(StringUtil::ToLowerAscii(item.path)))
        {
            AddTitle({}, item.path);
            AddGame(official, item.path, nullptr);
        }
    }
    return problems;
}

std::optional<std::string> MergeCollection::FindContent(const std::string& md5, const std::string& crc32) const
{
    if (const auto found = m_byMd5.find(StringUtil::ToUpperAscii(md5)); found != m_byMd5.end())
        return found->second;
    if (const auto found = m_byCrc32.find(StringUtil::ToUpperAscii(crc32)); found != m_byCrc32.end())
        return found->second;
    return std::nullopt;
}

} // namespace RetroManager
