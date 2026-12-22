#pragma once

#include "Data/Scraper/MediaFallback.h"

namespace RetroManager
{

// A media candidate or slot for game media: MediaFallback plus the kind of game image wanted (the old GameMediaFallback and
// GameMediaSourceConfig). ScraperGameMedia records refer to a GameMediaSourceConfig.
class GameMediaSourceConfig : public MediaFallback
{
    GD_CLASS_ABSTRACT(GameMediaSourceConfig, MediaFallback)

    GD_PROPERTY(GameImageMediaType, MediaType, GameImageMediaType::BoxFront)
    GD_ATTR_GROUP(MediaType, "Candidate")
    GD_ATTR_TOOLTIP(MediaType, "The kind of game image to look for")

public:
    GameMediaSourceConfig();
    ~GameMediaSourceConfig() override;
};

} // namespace RetroManager
