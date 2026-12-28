#pragma once

#include <filesystem>
#include <string>

#include "Data/RetroEnums.h"
#include "UniqueId.h"

namespace RetroManager
{

// A questionable Pixelcade match (score 0.5 up to 0.85) of a game's slot: not applied; the person decides (plan 5.7). Plain data.
struct PixelcadeReviewEntry
{
    std::string systemId;
    GenericData::UniqueId gameId;
    std::string gameName;
    // The slot's configuration id and name, and the media type of the chain level that asks Pixelcade (the type the node gets when accepted).
    GenericData::UniqueId slotId;
    std::string slotName;
    GameImageMediaType mediaType = GameImageMediaType::Marquee;
    // The candidate marquee: the absolute file and its name, and the score.
    std::filesystem::path file;
    std::string fileName;
    double score = 0.0;
};

} // namespace RetroManager
