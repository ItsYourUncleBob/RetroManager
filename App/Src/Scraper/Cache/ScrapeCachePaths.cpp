#include "Scraper/Cache/ScrapeCachePaths.h"

#include <format>

#include "StringUtil.h"

namespace RetroManager
{

namespace fs = std::filesystem;

fs::path ScrapeCachePaths::MediaCacheFile(const fs::path& root)
{
    return root / std::string(MediaCacheFileName);
}

fs::path ScrapeCachePaths::ScreenScraperFolder(const fs::path& root)
{
    return root / std::string(ScreenScraperFolderName);
}

fs::path ScrapeCachePaths::ScreenScraperFile(const fs::path& root, std::string_view systemId)
{
    return ScreenScraperFolder(root) / (GenericData::StringUtil::ToWide(systemId) + L".dat");
}

fs::path ScrapeCachePaths::SystemFolder(const fs::path& root, std::string_view systemId)
{
    return root / GenericData::StringUtil::ToWide(systemId);
}

std::string ScrapeCachePaths::FsSafe(std::string_view name)
{
    std::string safe(name);
    for (char& c : safe)
    {
        switch (c)
        {
        case '\\':
        case '/':
        case ':':
        case '*':
        case '?':
        case '"':
        case '<':
        case '>':
        case '|':
            c = '_';
            break;
        default:
            break;
        }
    }
    while (!safe.empty() && (safe.back() == '.' || safe.back() == ' '))
        safe.pop_back();
    return safe.empty() ? "_" : safe;
}

std::string ScrapeCachePaths::FileExtension(std::string_view format, std::string_view urlPath)
{
    std::string extension;
    if (!format.empty())
        extension = GenericData::StringUtil::ToLowerAscii(format);
    else
    {
        // QFileInfo::suffix(): what follows the last '.' of the file name part.
        const std::size_t slash = urlPath.find_last_of("/\\");
        const std::string_view fileName = slash == std::string_view::npos ? urlPath : urlPath.substr(slash + 1);
        const std::size_t dot = fileName.rfind('.');
        if (dot != std::string_view::npos)
            extension = GenericData::StringUtil::ToLowerAscii(fileName.substr(dot + 1));
    }
    return extension.empty() ? "png" : extension;
}

std::string ScrapeCachePaths::AllocateStorageLocation(const fs::path& systemFolder, std::string_view folderName, std::string_view typeName,
                                                      std::string_view extension)
{
    const fs::path gameFolder = systemFolder / GenericData::StringUtil::ToWide(folderName);
    std::error_code code;
    const std::string baseName = std::format("{}.{}", typeName, extension);
    if (!fs::exists(gameFolder / GenericData::StringUtil::ToWide(baseName), code))
        return std::format("{}/{}", folderName, baseName);
    for (int number = 1; number <= 9999; ++number)
    {
        const std::string name = std::format("{}_{:04}.{}", typeName, number, extension);
        if (!fs::exists(gameFolder / GenericData::StringUtil::ToWide(name), code))
            return std::format("{}/{}", folderName, name);
    }
    return std::format("{}/{}_overflow.{}", folderName, typeName, extension);
}

bool ScrapeCachePaths::IsAbsoluteLocation(std::string_view location)
{
    if (location.empty())
        return false;
    if (location[0] == '/' || location[0] == '\\')
        return true;
    const unsigned char first = static_cast<unsigned char>(location[0]);
    const bool letter = (first >= 'A' && first <= 'Z') || (first >= 'a' && first <= 'z');
    return letter && location.size() >= 3 && location[1] == ':' && (location[2] == '/' || location[2] == '\\');
}

fs::path ScrapeCachePaths::ResolveStorageLocation(const fs::path& root, std::string_view systemId, std::string_view storageLocation)
{
    if (storageLocation.empty())
        return {};
    if (IsAbsoluteLocation(storageLocation))
        return fs::path(GenericData::StringUtil::ToWide(storageLocation));
    if (root.empty() || systemId.empty())
        return {};
    return SystemFolder(root, systemId) / GenericData::StringUtil::ToWide(storageLocation);
}

} // namespace RetroManager
