#pragma once

#include "Scraper/Metadata/MetadataRunResult.h"
#include "Scraper/Scrape/ScrapeProgressSink.h"

namespace RetroManager
{

// Where a Scrape Metadata run reports to (the ScrapeProgressSink methods OnStarted(slots = 0, games), OnNote and OnScreenScraperStatus are called as
// well). Called from worker threads: cheap and thread-safe.
class MetadataRunSink : public ScrapeProgressSink
{
public:
    // After every game.
    virtual void OnMetadataProgress(const MetadataRunCounts& counts, const std::string& lastGame) { (void)counts; (void)lastGame; }
};

} // namespace RetroManager
