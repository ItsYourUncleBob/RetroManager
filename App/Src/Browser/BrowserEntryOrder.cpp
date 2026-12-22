#include "Browser/BrowserEntryOrder.h"

#include <algorithm>

#include "StringUtil.h"

namespace RetroManager
{

bool BrowserEntryOrder::Less(const FileEntry& a, const FileEntry& b)
{
    const bool folderA = IsFolder(a);
    const bool folderB = IsFolder(b);
    if (folderA != folderB)
        return folderA;
    const std::string lowerA = GenericData::StringUtil::ToLowerAscii(a.name);
    const std::string lowerB = GenericData::StringUtil::ToLowerAscii(b.name);
    if (lowerA != lowerB)
        return lowerA < lowerB;
    return a.name < b.name;
}

void BrowserEntryOrder::Sort(std::vector<FileEntry>& entries)
{
    std::ranges::stable_sort(entries, &BrowserEntryOrder::Less);
}

} // namespace RetroManager
