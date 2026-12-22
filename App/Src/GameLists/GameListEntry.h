#pragma once

#include <cstdint>
#include <map>
#include <string>

namespace RetroManager
{

// One <game> (or <folder>) of a gamelist.xml: a plain value. Every field the old reader read is here, with the same defaults (empty
// text, 0, false). Text is kept as found (names may have leading or trailing spaces); dates are kept as found too: see
// GameListValues::NormalizeDate.
struct GameListEntry
{
    // The <path> element, as found ("./Example Quest.sfc").
    std::string romPath;
    // The <name>; when missing, the file name of romPath without its extension; when that is empty too, "Game_<position>".
    std::string name;
    std::string description;
    // 0..1 as EmulationStation writes it; 0 when missing.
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
    // The <id> element.
    std::int32_t screenScraperId = 0;
    // The id attribute of <game> (what the old reader called GameId).
    std::int32_t gameId = 0;
    // The source attribute of <game> (for example "ScreenScraper"); empty when missing.
    std::string source;
    // <crc32>, or <hash> when there is no <crc32>.
    std::string crc32;
    std::string md5;
    std::string cheevosHash;
    std::int32_t cheevosId = 0;
    bool isFavorite = false;
    bool isHidden = false;
    bool isKidGame = false;
    std::int32_t playCount = 0;
    std::string lastPlayed;
    std::int32_t gameTime = 0;
    std::string multiDisk;

    // The fifteen standard media tags, as recorded ("./media/images/x.png").
    std::string image;
    std::string thumbnail;
    std::string marquee;
    std::string fanart;
    std::string boxback;
    std::string bezel;
    std::string map;
    std::string mix;
    std::string titleshot;
    std::string wheel;
    std::string magazine;
    std::string cartridge;
    std::string boxart;
    std::string video;
    std::string manual;

    // Every other tag with text, by lower-case tag name, value as found: the fifteen standard media tags again (so that a lookup by
    // tag works the same for all) and custom ones such as "controlpanel". The tags that are fields above are not in it.
    std::map<std::string, std::string> mediaPaths;

    // True for a <folder> element (EmulationStation folder entries).
    bool isFolder = false;
};

} // namespace RetroManager
