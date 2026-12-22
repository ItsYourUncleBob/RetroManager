#pragma once

#include <map>
#include <string>
#include <string_view>

#include "Sources/FileSource.h"

namespace RetroManager
{

// Where the ROMs of a system are in a source: the one place that decides how a system id and a folder name go together. Today the
// folder has the system's id ("snes"), in the source's own layout (FileSource::SystemDirectory: "/roms/snes" or "/snes"); a
// folder with another name for a system (an open question) is added with SetFolderName without changing any caller.
class SystemFolderMap
{
public:
    // Uses `folderName` (just the name, no slash) for the system in every source.
    void SetFolderName(std::string_view systemId, std::string_view folderName);

    // The share path of the system's ROM folder in the source ("/roms/snes"). The folder need not exist.
    [[nodiscard]] std::string DirectoryFor(const FileSource& source, std::string_view systemId) const;

private:
    std::map<std::string, std::string, std::less<>> m_folderNames;
};

} // namespace RetroManager
