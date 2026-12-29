#pragma once

#include <expected>

#include "Error.h"
#include "GDDocument.h"
#include "Scraper/Metadata/MetadataSnapshot.h"
#include "Scraper/Scrape/ScrapeCacheNames.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Reads the project for a Scrape Metadata run (main thread, nothing is changed). The scope is a scrape's: Project and System take the games that are
// effectively included, Games takes exactly the games it is given (ScrapeScopeRequest; SystemImages is not a metadata scope). Per system the source
// choice is the first ScraperSystemConfig that covers it and chooses one (MetadataSource other than Any), else the project's. `cacheNames`
// (optional) is as for ScrapeSnapshotBuilder::Build.
class MetadataSnapshotBuilder
{
public:
    MetadataSnapshotBuilder() = delete;

    [[nodiscard]] static std::expected<MetadataSnapshot, GenericData::Error> Build(const GenericData::GDDocument& document, const ScrapeScopeRequest& request,
                                                                                   const RetroSystemTable& table, const ScrapeCacheNames* cacheNames = nullptr);
};

} // namespace RetroManager
