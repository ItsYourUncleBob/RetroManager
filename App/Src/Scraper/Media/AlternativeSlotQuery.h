#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Data/RetroEnums.h"

namespace RetroManager
{

// Everything AlternativeSlotCheck needs to know about one game slot, as plain data: it is made on the main thread from the model (the icon of a
// cell) or on a scrape's worker from the snapshot (the value a scrape stores), and read by the one rule.
struct AlternativeSlotQuery
{
    // A media type of the slot's chain and the source setting that applies to it (the first configuration of the chain with that type; Any already
    // replaced by the project's default source).
    struct TypeSource
    {
        GameImageMediaType type = GameImageMediaType::BoxFront;
        ImageSource source = ImageSource::LaunchBoxFirst;
    };

    // The system: the integer of the media cache, the table id, the LaunchBox platform names (null: none) and whether it is an arcade system.
    // `launchBoxNames` is not owned and must outlive the query.
    std::int32_t cacheId = 0;
    std::string systemId;
    const std::vector<std::string>* launchBoxNames = nullptr;
    bool isArcade = false;

    // The game: the name its cache records and ScreenScraper answer are stored under, its own name and its ROM path (LaunchBox is asked by those).
    std::string cacheName;
    std::string gameName;
    std::string romPath;

    // The picture the slot shows now (all empty when it shows none, or one that no source offers: a local image).
    std::string currentUrl;
    std::string currentCrc;
    std::string currentLocation;

    // The media types of the slot's chain, its own first, each once.
    std::vector<TypeSource> types;
};

} // namespace RetroManager
