#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "Import/ImportMediaKinds.h"
#include "UniqueId.h"

namespace RetroManager
{

class RetroGame;

// The properties of a RetroGame that an import reads or writes, as a plain value (the model is never touched off the main thread). The
// selection fields (IsIncluded, MakeFavorite, MakeKidGame, OurRanking) are not here: an import never writes them (a new game is
// included, which is its own item of the plan).
struct ImportGameValues
{
    // The item name of the game: the name of the gamelist entry. Property "Name".
    std::string name;
    std::string romPath;
    std::string description;
    float rating = 0.0f;
    std::string releaseDate;
    std::string developer;
    std::string publisher;
    std::string genre;
    std::int32_t genreId = 0;
    std::string players;
    std::string language;
    std::string region;
    std::string playMode;
    std::string family;
    std::string arcadeSystemName;
    std::string sortName;
    std::string tags;
    std::int32_t screenScraperId = 0;
    std::int32_t gameId = 0;
    std::string crc32;
    std::string md5;
    std::string sha1;
    std::string cheevosHash;
    std::int32_t cheevosId = 0;
    bool isFavorite = false;
    bool isHidden = false;
    bool isKidGame = false;
    std::int32_t playCount = 0;
    std::string lastPlayed;
    std::int32_t gameTime = 0;
    std::string multiDisk;
    // The fifteen standard media paths, in ImportMediaKinds order, and the source each came from (the null id: none).
    std::array<std::string, ImportMediaKinds::Count> media;
    std::array<GenericData::UniqueId, ImportMediaKinds::Count> sourceForMedia;
    // Tag to path for the other tags, sorted by tag.
    std::map<std::string, std::string> customMedia;
    GenericData::UniqueId sourceForRom;
    // The property names whose value the user typed or a scraper found (MetadataOrigins other than Source): an import leaves them alone.
    std::vector<std::string> protectedFields;

    // What the game holds now.
    [[nodiscard]] static ImportGameValues FromGame(const RetroGame& game);
    // Writes every field with the typed setters (for a game that is not in a project yet: a new game, or the scratch object that turns
    // plain values into property values). Does not touch the selection fields, the origins or the other hashes' protection.
    void ApplyTo(RetroGame& game) const;

    [[nodiscard]] bool IsProtected(std::string_view field) const;
};

} // namespace RetroManager
