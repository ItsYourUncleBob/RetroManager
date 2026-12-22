#include "Import/FolderSkipList.h"

#include <string>

#include "StringUtil.h"

namespace RetroManager
{

bool FolderSkipList::IsSkippedFolder(std::string_view name)
{
    if (name.empty() || name.front() == '.')
        return true;
    const std::string lower = GenericData::StringUtil::ToLowerAscii(name);
    if (lower == "media" || lower == "images" || lower == "videos" || lower == "manuals" || lower == "snap" || lower == "wheel" || lower == "marquee")
        return true;
    return lower.starts_with("downloaded_");
}

bool FolderSkipList::IsSkippedFile(std::string_view name)
{
    if (name.empty() || name.front() == '.')
        return true;
    return GenericData::StringUtil::EqualsIgnoreCase(name, "gamelist.xml");
}

} // namespace RetroManager
