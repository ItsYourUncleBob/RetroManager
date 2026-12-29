#pragma once

#include <expected>
#include <string>

#include "Error.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Scraper/Metadata/MetadataReport.h"
#include "Scraper/Metadata/MetadataRunResult.h"

namespace RetroManager
{

// Puts the text a run found into the project (main thread), as ONE undo step through one transaction of the command stack. Each game is planned again
// against what it holds NOW (MetadataChangePlanner), so a value or an origin that changed since the snapshot is respected: a field whose origin is User
// is never changed; any other field gets the scraped value when it is not empty and differs, and its origin becomes ScrapedScreenScraper or
// ScrapedLaunchBox (one MetadataOrigins command per changed game, undone with the rest). A name is changed only when the run was made with
// ScrapeGameNames on, and only after the game's ScraperGame has its CacheName (created and set in the same transaction when it was missing), so
// the records the cache keeps for the game are still found under the new name. Nothing is changed, and no undo step made, when there is nothing to do.
class MetadataApplier
{
public:
    MetadataApplier() = delete;

    // `undoText` is the start of the undo step's text; the step is named "<undoText>: N field(s) of M game(s)".
    // The report has the run's numbers and what was changed. An Error only when the document is not a project.
    [[nodiscard]] static std::expected<MetadataReport, GenericData::Error> Apply(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                                const MetadataRunResult& run, std::string undoText = "Scrape Metadata");
};

} // namespace RetroManager
