#include "Import/SystemFolderMap.h"

#include "Sources/SharePath.h"

namespace RetroManager
{

void SystemFolderMap::SetFolderName(std::string_view systemId, std::string_view folderName)
{
    m_folderNames[std::string(systemId)] = std::string(folderName);
}

std::string SystemFolderMap::DirectoryFor(const FileSource& source, std::string_view systemId) const
{
    const std::string standard = source.SystemDirectory(systemId);
    const auto found = m_folderNames.find(systemId);
    if (found == m_folderNames.end())
        return standard;
    return SharePath::Join(SharePath::Parent(standard), found->second);
}

} // namespace RetroManager
