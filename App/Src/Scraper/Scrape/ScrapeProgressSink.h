#pragma once

#include <string>

#include "Scraper/Scrape/ScrapeResult.h"
#include "Scraper/ScreenScraper/ScreenScraperLiveSource.h"

namespace RetroManager
{

// Where a run reports to. Every method is called from a worker thread of the run (any of them, possibly at the same time) and must be cheap
// and thread-safe: store a number, post to the main-thread queue, take a short lock. The default methods do nothing. Texts never hold a
// credential or an unredacted ScreenScraper URL.
class ScrapeProgressSink
{
public:
    virtual ~ScrapeProgressSink() = default;

    // Once, before the first slot: the number of slots and games the run covers.
    virtual void OnStarted(std::size_t slots, std::size_t games) { (void)slots; (void)games; }
    // A worker starts a slot.
    virtual void OnSlotStarted(const std::string& systemId, const std::string& gameName, const std::string& slotName)
    {
        (void)systemId; (void)gameName; (void)slotName;
    }
    // A slot ended; `counts` are the totals after it.
    virtual void OnSlotFinished(const ScrapeSlotResult& result, const ScrapeCounts& counts) { (void)result; (void)counts; }
    // Bytes were received (the total so far).
    virtual void OnBytes(std::uint64_t totalBytes) { (void)totalBytes; }
    // Bytes of videos and manuals were received (the total so far, apart from OnBytes, which is for pictures); called while a large file comes.
    virtual void OnFileBytes(std::uint64_t totalBytes) { (void)totalBytes; }
    // The ScreenScraper limits became known or changed, or ScreenScraper was switched off.
    virtual void OnScreenScraperStatus(const ScrapeScreenScraperStatus& status) { (void)status; }
    // The run starts to use `source` for ScreenScraper (how many requests are in flight now, the peak, the requests made) and, with null, stops:
    // the source is valid from the first call until the call with null, which comes before the run returns. A sink that shows the numbers
    // reads the source when it is asked (not on every request) and keeps a last copy at the call with null.
    virtual void OnScreenScraperLive(const ScreenScraperLiveSource* source) { (void)source; }
    // A fetch of alternatives added this record (with its file) to the cache; the first call is as soon as the first one is there.
    virtual void OnAlternativeAdded(const MediaRecord& record) { (void)record; }
    // A message for the person (once per cause): ScreenScraper switched off, a missing file, ...
    virtual void OnNote(const std::string& text) { (void)text; }
};

} // namespace RetroManager
