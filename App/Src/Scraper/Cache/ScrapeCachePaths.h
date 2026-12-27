#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace RetroManager
{

// Where the scrape cache keeps things, as the old RetroScraper lays them out (survey 4.2, Docs/Design/ScrapeCache.md):
//
//   <root>/MediaCache.dat
//   <root>/ScreenScraperCache/<system>.dat
//   <root>/.retromanager.lock
//   <root>/<system>/<FsSafe(game name)>/<Type>.<ext>, <Type>_0001.<ext> ... _9999, then <Type>_overflow.<ext>
//   <root>/<system>/_System/<SystemType>.<ext>
//
// <system> is the system id (the roms folder name, the old platform enum name in lower case without its leading "k"). A record's storage
// location is relative to <root>/<system>/ (for example "Example Game/BoxFront.png"), or an absolute path to a file the user referred to in
// place (media from a local file; it is never copied into the cache).
class ScrapeCachePaths
{
public:
    ScrapeCachePaths() = delete;

    static constexpr std::string_view MediaCacheFileName = "MediaCache.dat";
    static constexpr std::string_view ScreenScraperFolderName = "ScreenScraperCache";
    static constexpr std::string_view LockFileName = ".retromanager.lock";
    // The folder of a system's own media, beside the game folders.
    static constexpr std::string_view SystemMediaFolderName = "_System";

    [[nodiscard]] static std::filesystem::path MediaCacheFile(const std::filesystem::path& root);
    [[nodiscard]] static std::filesystem::path ScreenScraperFolder(const std::filesystem::path& root);
    [[nodiscard]] static std::filesystem::path ScreenScraperFile(const std::filesystem::path& root, std::string_view systemId);
    [[nodiscard]] static std::filesystem::path SystemFolder(const std::filesystem::path& root, std::string_view systemId);

    // A game name as a folder name: each of \ / : * ? " < > | becomes '_', trailing '.' and ' ' are removed, an empty result is "_".
    [[nodiscard]] static std::string FsSafe(std::string_view name);

    // The file extension of a downloaded file (lower case, no dot): the source's `format` when it has one, else the suffix of the URL's path
    // (after its last '.'), else "png".
    [[nodiscard]] static std::string FileExtension(std::string_view format, std::string_view urlPath);

    // The storage location (relative to the system's folder) for a new file: "<folder>/<typeName>.<ext>", or with the first free number
    // "<folder>/<typeName>_0001.<ext>" ... "_9999", or "<folder>/<typeName>_overflow.<ext>" when all of them exist. `systemFolder` is checked
    // for existing files; nothing is created. `folderName` is FsSafe(game name) or SystemMediaFolderName.
    [[nodiscard]] static std::string AllocateStorageLocation(const std::filesystem::path& systemFolder, std::string_view folderName,
                                                             std::string_view typeName, std::string_view extension);

    // The file a storage location names: empty for an empty location; an absolute location unchanged; otherwise <root>/<system>/<location>
    // (empty when the root or system is empty).
    [[nodiscard]] static std::filesystem::path ResolveStorageLocation(const std::filesystem::path& root, std::string_view systemId,
                                                                      std::string_view storageLocation);
    // True for a location the old tool takes as absolute: it starts with '/' or '\\' or with a drive letter, ':' and a separator.
    [[nodiscard]] static bool IsAbsoluteLocation(std::string_view storageLocation);
};

} // namespace RetroManager
