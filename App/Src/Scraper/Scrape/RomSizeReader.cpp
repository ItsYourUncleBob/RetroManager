#include "Scraper/Scrape/RomSizeReader.h"

#include <memory>

#include "Sources/ShareFolder.h"
#include "StringUtil.h"
#include "ZipReader.h"

namespace RetroManager
{

std::uint64_t RomSizeReader::Read(const std::filesystem::path& sourceFolder, const std::string& systemFolder, const std::string& romPath)
{
    if (sourceFolder.empty() || systemFolder.empty() || romPath.empty())
        return 0;
    const auto folder = ShareFolder::Open(sourceFolder);
    if (!folder)
        return 0;
    const auto file = (*folder)->OpenFile((*folder)->ResolveSharePath(systemFolder, romPath));
    if (!file)
        return 0;
    const std::uint64_t fileSize = (*file)->Size();
    if (!GenericData::StringUtil::ToLowerAscii(romPath).ends_with(".zip"))
        return fileSize;
    const auto zip = GenericData::ZipReader::Open(**file);
    if (!zip)
        return fileSize;
    const GenericData::ZipEntry* only = nullptr;
    for (const GenericData::ZipEntry& entry : zip->Entries())
    {
        if (entry.isDirectory)
            continue;
        if (only != nullptr)
            return fileSize;
        only = &entry;
    }
    // An entry that cannot be read is hashed as the file it is in, so the file's size goes with that.
    return only != nullptr && only->isReadable ? only->uncompressedSize : fileSize;
}

} // namespace RetroManager
