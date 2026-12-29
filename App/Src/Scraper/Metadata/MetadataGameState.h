#pragma once

#include <array>
#include <optional>
#include <string>

#include "Data/RetroEnums.h"
#include "Scraper/Metadata/MetadataField.h"
#include "UniqueId.h"

namespace RetroManager
{

class RetroGame;

// What a game holds now of the fields Scrape Metadata can fill, with where each came from: plain values, so that a worker thread may read them.
struct MetadataGameState
{
    GenericData::UniqueId gameId;
    std::string name;
    std::string description;
    float rating = 0.0f;
    std::string releaseDate;
    std::string developer;
    std::string publisher;
    std::string genre;
    std::string players;
    std::string family;
    // The recorded origin of each field (indexed by MetadataFields::Index); not set when MetadataOrigins does not list the field (it came from the
    // source, or nobody knows).
    std::array<std::optional<MetadataOrigin>, MetadataFields::Count> origins;

    // The game's values and origins (main thread).
    [[nodiscard]] static MetadataGameState Read(const RetroGame& game);

    [[nodiscard]] bool IsUser(MetadataField field) const;
    // The text of a field (a rating as text is not meaningful: empty).
    [[nodiscard]] const std::string& Text(MetadataField field) const;
};

} // namespace RetroManager
