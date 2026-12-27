#pragma once

#include <atomic>
#include <expected>
#include <memory>

#include "Error.h"
#include "GDWorkerTask.h"
#include "Scraper/Scrape/ScrapeProgressState.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"
#include "Scraper/Scrape/ScreenScraperCacheFill.h"

namespace RetroManager
{

// The ScreenScraper cache fill on a worker thread: connects ScreenScraper, then runs ScreenScraperCacheFill (blocking, threads of its own).
// Everything is owned by the task or shared with the job that shows the progress. Read the result on the main thread after delivery.
class ScreenScraperCacheFillTask : public GenericData::GDWorkerTask
{
public:
    ScreenScraperCacheFillTask(std::shared_ptr<ScrapeServices> services, std::shared_ptr<const ScrapeSnapshot> snapshot, ScreenScraperCacheFillOptions options,
                               std::shared_ptr<ScrapeProgressState> progress, std::shared_ptr<std::atomic<bool>> cancel);
    void Run() override;

    // The fill, or why there is none (ScreenScraper could not be set up, the cache is locked, ...). The notes of the services are in front.
    [[nodiscard]] const std::expected<ScreenScraperCacheFillResult, GenericData::Error>& Result() const { return m_result; }

private:
    std::shared_ptr<ScrapeServices> m_services;
    std::shared_ptr<const ScrapeSnapshot> m_snapshot;
    ScreenScraperCacheFillOptions m_options;
    std::shared_ptr<ScrapeProgressState> m_progress;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    std::expected<ScreenScraperCacheFillResult, GenericData::Error> m_result = std::unexpected(GenericData::Error("The cache fill did not run"));
};

} // namespace RetroManager