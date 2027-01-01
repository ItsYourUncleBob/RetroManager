#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "Data/RetroEnums.h"
#include "UniqueId.h"

namespace RetroManager
{

// One source of the project as a plain value (taken on the main thread, read by workers): a RetroImageSource or RetroFolderSource with
// its usage flags and its metadata map. The position in the snapshot's list is the priority.
struct ImportSourceInfo
{
    GenericData::UniqueId id;
    // The item name of the source.
    std::string name;
    bool isImage = false;
    // The path as typed in the project (Filename or FolderPath) and the absolute path it is read from (a relative path is resolved
    // against the project folder).
    std::string configuredPath;
    std::filesystem::path location;
    bool useInImport = true;
    bool useForRoms = false;
    bool useForMetaData = false;
    bool useForBios = false;
    bool gameListIsComplete = false;
    bool skipEntriesWithoutDescription = false;
    bool neverWriteIntoSource = false;
    // Extra games (ROM hacks, homebrew): added not included, and matched with other games by ROM path only.
    bool newGamesNotIncluded = false;
    std::string mediaSearchPattern;
    MetaDataListMode mode = MetaDataListMode::Include;
    // (SrcTag, DstTag) of the MetaDataMapEntry children, in order, as typed.
    std::vector<std::pair<std::string, std::string>> mapEntries;

    // True when this source is read when games are imported and supplies games.
    [[nodiscard]] bool SuppliesGames() const { return useInImport && useForRoms; }
    // True when this source is read when games are imported and supplies media.
    [[nodiscard]] bool SuppliesMetaData() const { return useInImport && useForMetaData; }
};

} // namespace RetroManager
