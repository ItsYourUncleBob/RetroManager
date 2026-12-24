#include "Import/ImportScanMerge.h"

#include <unordered_set>

namespace RetroManager
{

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
    read.entries.reserve(read.entries.size() + scan.roms.size());
    for (const RomCandidate& rom : scan.roms)
    {
        const std::string key = CoverKey(rom.relativePath);
        bool covered = listed.contains(key);
        for (std::size_t slash = key.find('/'); !covered && slash != std::string::npos; slash = key.find('/', slash + 1))
            covered = listed.contains(key.substr(0, slash));
        if (covered)
            continue;
        ImportEntry item;
        item.fromScan = true;
        item.entry.romPath = "./" + rom.relativePath;
        item.entry.name = rom.defaultName;
        read.entries.push_back(std::move(item));
        ++added;
    }
    return added;
}

} // namespace RetroManager
