#include "Import/ImportScanMerge.h"

#include <unordered_map>
#include <unordered_set>

#include "StringUtil.h"

namespace RetroManager
{

using GenericData::StringUtil;

std::string ImportScanMerge::CoverKey(std::string_view path)
{
    std::string key(path);
    for (char& c : key)
    {
        if (c == '\\')
            c = '/';
    }
    std::size_t start = 0;
    while (start < key.size() && (key[start] == '/' || (key[start] == '.' && start + 1 < key.size() && key[start + 1] == '/')))
        start += key[start] == '/' ? 1 : 2;
    std::size_t end = key.size();
    while (end > start && key[end - 1] == '/')
        --end;
    return key.substr(start, end - start);
}

std::size_t ImportScanMerge::AddUncovered(ImportListRead& read, const RomScanResult& scan)
{
    std::unordered_set<std::string> listed;
    listed.reserve(read.entries.size());
    for (const ImportEntry& item : read.entries)
        listed.insert(CoverKey(item.entry.romPath));

    std::size_t added = 0;
    read.entries.reserve(read.entries.size() + scan.roms.size() + scan.parts.size());
    for (const std::vector<RomCandidate>* roms : {&scan.roms, &scan.parts})
    {
        for (const RomCandidate& rom : *roms)
        {
            const std::string key = CoverKey(rom.relativePath);
            bool covered = listed.contains(key);
            for (std::size_t slash = key.find('/'); !covered && slash != std::string::npos; slash = key.find('/', slash + 1))
                covered = listed.contains(key.substr(0, slash));
            if (covered)
                continue;
            ImportEntry item;
            item.fromScan = true;
            item.namedByPlaylist = roms == &scan.parts;
            item.entry.romPath = "./" + rom.relativePath;
            item.entry.name = rom.defaultName;
            read.entries.push_back(std::move(item));
            ++added;
        }
    }
    return added;
}

void ImportScanMerge::MarkParts(ImportListRead& read, const std::vector<RomPlaylistLink>& links, bool arcade)
{
    // The keys of the entries, and of the listed ones, as written (playlists) and in lower case (arcade sets).
    std::vector<std::string> keys;
    keys.reserve(read.entries.size());
    std::unordered_set<std::string> listed;
    std::unordered_set<std::string> allLower;
    std::unordered_set<std::string> listedLower;
    allLower.reserve(read.entries.size());
    for (const ImportEntry& item : read.entries)
    {
        keys.push_back(CoverKey(item.entry.romPath));
        std::string lower = StringUtil::ToLowerAscii(keys.back());
        if (!item.fromScan)
        {
            listed.insert(keys.back());
            listedLower.insert(lower);
        }
        allLower.insert(std::move(lower));
    }

    // member -> one of its playlists is listed
    std::unordered_map<std::string, bool> members;
    members.reserve(links.size());
    for (const RomPlaylistLink& link : links)
        members[CoverKey(link.member)] |= listed.contains(CoverKey(link.playlist));

    for (std::size_t i = 0; i < read.entries.size(); ++i)
    {
        ImportEntry& item = read.entries[i];
        if (const auto member = members.find(keys[i]); member != members.end())
        {
            item.namedByPlaylist = true;
            item.playlistListed = member->second;
        }

        const std::string key = StringUtil::ToLowerAscii(keys[i]);
        const std::size_t slash = key.rfind('/');
        if (slash == std::string::npos)
            continue;
        const std::string folder = key.substr(0, slash);
        if (arcade)
        {
            for (const char* extension : {".zip", ".7z"})
            {
                const std::string set = folder + extension;
                if (!allLower.contains(set))
                    continue;
                item.inSetFolder = true;
                item.ownerListed = item.ownerListed || listedLower.contains(set);
            }
        }
        // "<here>/roms/<name>.zip" beside "<here>/<name>.daphne".
        if (!item.inSetFolder && key.ends_with(".zip") && (folder == "roms" || folder.ends_with("/roms")))
        {
            const std::string owner = folder.substr(0, folder.size() - 4) + key.substr(slash + 1, key.size() - slash - 5) + ".daphne";
            if (allLower.contains(owner))
            {
                item.daphneCompanion = true;
                item.ownerListed = listedLower.contains(owner);
            }
        }
    }
}

} // namespace RetroManager
