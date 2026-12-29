#pragma once

#include <memory>
#include <optional>

#include "Scraper/LaunchBox/LaunchBoxRequest.h"
#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Scraper/LaunchBox/LaunchBoxTextIndex.h"
#include "Scraper/Metadata/MetadataText.h"

namespace RetroManager
{

// The LaunchBox text of a game, in the forms RetroGame holds, from the text part of the index. The game is found as the images are (the resolver: the
// ROM name for an arcade system, then the normalised name on each platform of the system); the record is read by its DatabaseID. Nothing is
// asked of the network. It holds nothing that changes, so any number of threads may call it at once.
//
// From a record: Name is the game's name; Description its overview; Rating the community rating out of 5 as 0 to 1 (none when the record has no
// rating); ReleaseDate the release date, else the release year (MetadataDate; the year alone is 1 January); Developer, Publisher as written;
// Genre the genres ("Action;Platform" becomes "Action, Platform"); Players the largest number of players (none when 0). Texts are cleaned
// (MetadataTextCleaner); an empty one is not set. Family is not in LaunchBox's data.
class LaunchBoxTextSource
{
public:
    // `text` is held for the life of the source (the whole run).
    LaunchBoxTextSource(const LaunchBoxResolver& resolver, std::shared_ptr<const LaunchBoxTextIndex> text);

    // The text of the game the request names; none when the game is not found or LaunchBox has no record of it.
    [[nodiscard]] std::optional<MetadataText> Find(const LaunchBoxRequest& request) const;
    // The text of a record, by the DatabaseID; none when there is no record.
    [[nodiscard]] std::optional<MetadataText> FindById(std::int32_t databaseId) const;
    // The conversion of one record (public so that it can be tested alone).
    [[nodiscard]] static MetadataText FromEntry(const LaunchBoxTextIndex::Entry& entry);

private:
    const LaunchBoxResolver& m_resolver;
    std::shared_ptr<const LaunchBoxTextIndex> m_text;
};

} // namespace RetroManager
