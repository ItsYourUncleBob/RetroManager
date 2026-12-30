#pragma once

#include "Data/Games/RetroGame.h"
#include "Data/RetroDataBase.h"

namespace RetroManager
{

// What was scraped for one game (was RetroScraperGame). The game's name, ROM path and hashes are read through Game.
class ScraperGame : public GDItem
{
    GD_CLASS(ScraperGame, GDItem)
    GD_NAME_READ_ONLY
    GD_CLASS_ICON("description")
    GD_ALLOWED_CHILDREN(ScraperGameMedia)

    GD_REFERENCE(RetroGame, Game)
    GD_ATTR_READONLY(Game)
    GD_ATTR_GROUP(Game, "Game")
    GD_ATTR_TOOLTIP(Game, "The game of the project this scraped data belongs to")
    GD_PROPERTY(std::string, ScreenScraperGameId, "")
    GD_ATTR_GROUP(ScreenScraperGameId, "Game")
    GD_ATTR_TOOLTIP(ScreenScraperGameId, "ScreenScraper's internal game ID, either captured from the source gamelist.xml (its 'id' attribute) or learned after a successful ScreenScraper match. Once set, future scrapes look this game up directly instead of matching by hash or name. A ScreenScraper id on the RetroGame is used first.")
    GD_PROPERTY(std::string, CacheName, "")
    GD_ATTR_READONLY(CacheName)
    GD_ATTR_GROUP(CacheName, "Game")
    GD_ATTR_TOOLTIP(CacheName, "The game name this game's cache records are stored under, fixed when the game is first scraped, so renaming the game later does not orphan its cached media")
    GD_PROPERTY_DICTIONARY(std::string, std::string, ProcessedImageTags)
    GD_ATTR_HIDDEN(ProcessedImageTags)
    GD_ATTR_GROUP(ProcessedImageTags, "Hidden")
    GD_ATTR_TOOLTIP(ProcessedImageTags, "The staleness tag of each generated image output, keyed by output tag; managed by the image generator")

public:
    ScraperGame();
    ~ScraperGame() override;
};

} // namespace RetroManager
