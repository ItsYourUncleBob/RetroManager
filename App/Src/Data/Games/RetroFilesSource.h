#pragma once

#include "Data/RetroDataBase.h"
#include "Data/RetroEnums.h"

namespace RetroManager
{

// Base of the two kinds of source (was BatoceraFilesRef): both are ways of reaching a device's files. Each source is
// a GamesConfig child; RetroGame refers to the source an item came from.
class RetroFilesSource : public GDItem
{
    GD_CLASS_ABSTRACT(RetroFilesSource, GDItem)
    GD_ALLOWED_CHILDREN(MetaDataMapEntry)

    GD_PROPERTY(bool, UseInImport, true)
    GD_ATTR_GROUP(UseInImport, "Usage")
    GD_ATTR_TOOLTIP(UseInImport, "Read this source when games are imported")
    GD_PROPERTY(bool, UseForRoms, false)
    GD_ATTR_GROUP(UseForRoms, "Usage")
    GD_ATTR_TOOLTIP(UseForRoms, "Take ROM files from this source")
    GD_PROPERTY(bool, UseForMetaData, false)
    GD_ATTR_GROUP(UseForMetaData, "Usage")
    GD_ATTR_TOOLTIP(UseForMetaData, "Take game media from this source on import (text metadata comes from the source of the ROM)")
    GD_PROPERTY(bool, UseForBios, false)
    GD_ATTR_GROUP(UseForBios, "Usage")
    GD_ATTR_TOOLTIP(UseForBios, "Take BIOS files from this source")
    GD_PROPERTY(std::string, MediaSearchPattern, "")
    GD_ATTR_GROUP(MediaSearchPattern, "Usage")
    GD_ATTR_TOOLTIP(MediaSearchPattern, "If not empty, used as the search string for media. For example media/{Tag}/{GameName}.*. If empty, the tags in gamelist.xml are used")
    GD_PROPERTY(MetaDataListMode, MetaDataMode, MetaDataListMode::Include)
    GD_ATTR_GROUP(MetaDataMode, "Usage")
    GD_ATTR_TOOLTIP(MetaDataMode, "Controls how the child metadata map entries filter media kinds. Include: only contribute the listed kinds (with optional remaps). Exclude: contribute everything except the listed kinds. An empty list means all kinds are contributed regardless of this setting.")
    GD_PROPERTY(bool, GameListIsComplete, false)
    GD_ATTR_GROUP(GameListIsComplete, "Usage")
    GD_ATTR_TOOLTIP(GameListIsComplete, "The game lists of this source name every game: where a system has a gamelist.xml, a file it does not name is not imported. A system without a list is scanned as usual")
    GD_PROPERTY(bool, SkipEntriesWithoutDescription, false)
    GD_ATTR_GROUP(SkipEntriesWithoutDescription, "Usage")
    GD_ATTR_TOOLTIP(SkipEntriesWithoutDescription, "Do not import a game list entry that has no description (useful for some disk images, whose BIOS sets have none)")
    GD_PROPERTY(bool, NeverWriteIntoSource, false)
    GD_ATTR_GROUP(NeverWriteIntoSource, "Usage")
    GD_ATTR_TOOLTIP(NeverWriteIntoSource, "Never write anything into this source: Compute Hashes keeps its ROM index beside the project")
    GD_PROPERTY(bool, NewGamesNotIncluded, false)
    GD_ATTR_GROUP(NewGamesNotIncluded, "Usage")
    GD_ATTR_TOOLTIP(NewGamesNotIncluded, "For ROM hacks and homebrew: games added from this source are not included, they are matched with other games by ROM path only, and Filter By List File leaves them alone")

public:
    RetroFilesSource();
    ~RetroFilesSource() override;
};

} // namespace RetroManager
