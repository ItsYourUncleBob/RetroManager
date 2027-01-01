#pragma once

#include <optional>
#include <string>
#include <vector>

#include "Scraper/ScreenScraper/ScreenScraperMediaEntry.h"

namespace RetroManager
{

// What jeuInfos.php told about one game. A game that was not found is a failure of the call (ScreenScraperError::NotFound), not a
// value of this type.
struct ScreenScraperGameInfo
{
    // ScreenScraper's id of the game (jeuid).
    std::string gameId;
    // The system the game is filed under, which may differ from the one asked for.
    std::string systemId;
    std::string name;
    // The game object's "notgame": ScreenScraper says the file is not a game (a demo, an application, a BIOS ...). No value: it does not say.
    std::optional<bool> notGame;
    // Everything in medias[], both parent "jeu" and parent "systeme".
    std::vector<ScreenScraperMediaEntry> medias;
    // The whole answer as JSON text with everything that identifies the account or carries a credential removed
    // (ScreenScraperRawStore::Scrub): safe to write to a file.
    std::string scrubbedJson;
};

} // namespace RetroManager
