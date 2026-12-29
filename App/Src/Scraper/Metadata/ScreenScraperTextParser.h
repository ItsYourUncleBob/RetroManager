#pragma once

#include <expected>
#include <string_view>

#include "Error.h"
#include "JsonValue.h"
#include "Scraper/Metadata/MetadataPreferences.h"
#include "Scraper/Metadata/MetadataText.h"

namespace RetroManager
{

// Reads the text of a game from a stored jeuInfos answer (ScreenScraperRawStore, scrubbed): the wire names are those of `response.jeu`:
//   noms[{region,text}]        the name: the first region of the preferences that has one, else the first
//   synopsis[{langue,text}]    the description: the first language of the preferences that has one, else the first
//   note{text} or note         the rating, out of 20, as 0 to 1 (0 or absent: none)
//   dates[{region,text}]       the release date, "1991", "1991-06" or "1991-06-23": the first region that has a valid one, else the first
//   developpeur, editeur       {text} or a string
//   joueurs                    {text} or a string (the players as ScreenScraper writes them, "1-2")
//   genres[], familles[]       items with noms[{langue,text}] (or a name text); each by language; distinct names joined with ", "
// Text is decoded and cleaned (MetadataTextCleaner). A field the answer does not have, or has empty, is not set. No instances.
class ScreenScraperTextParser
{
public:
    ScreenScraperTextParser() = delete;

    // An Error when the text is not JSON or has no game; an answer with a game and no text gives an empty MetadataText.
    [[nodiscard]] static std::expected<MetadataText, GenericData::Error> Parse(std::string_view json, const MetadataPreferences& preferences);
    // The same over a parsed document.
    [[nodiscard]] static std::expected<MetadataText, GenericData::Error> Parse(const GenericData::JsonValue& root, const MetadataPreferences& preferences);
};

} // namespace RetroManager
