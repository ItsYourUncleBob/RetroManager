#pragma once

#include <atomic>
#include <expected>
#include <memory>

#include "Error.h"
#include "GDWorkerTask.h"
#include "Scraper/Scrape/ScrapeEngineOptions.h"
#include "Scraper/Scrape/ScrapeProgressState.h"
#include "Scraper/Scrape/ScrapeResult.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"

namespace RetroManager
{

// A scrape on a worker thread: connects ScreenScraper (the one network request of the setup), then runs the ScrapeEngine, which blocks and uses
// threads of its own. The task owns what it works with (the services, the snapshot, the options); the progress state and the cancel flag are
// shared with the job that shows them. Nothing here touches the model. Read the result on the main thread after delivery.
class ScrapeRunTask : public GenericData::GDWorkerTask
{
public:
    // Which engine run the task makes: the snapshot must have been made for it (ScrapeSnapshotBuilder::Purpose).
    enum class Kind
    {
        Scrape,
        Reevaluate,
        Alternatives
    };
    ScrapeRunTask(std::shared_ptr<ScrapeServices> services, std::shared_ptr<const ScrapeSnapshot> snapshot, ScrapeEngineOptions options,
                  std::shared_ptr<ScrapeProgressState> progress, std::shared_ptr<std::atomic<bool>> cancel, Kind kind = Kind::Scrape);
    void Run() override;

    // The run, or why there is none (the lock on the cache is held by another program, the cache cannot be read, ...). A cancelled run is a
    // result with `cancelled` set. The notes of the services and of the snapshot are in front of the run's own notes.
    [[nodiscard]] const std::expected<ScrapeRunResult, GenericData::Error>& Result() const { return m_result; }

private:
    std::shared_ptr<ScrapeServices> m_services;
    std::shared_ptr<const ScrapeSnapshot> m_snapshot;
    ScrapeEngineOptions m_options;
    std::shared_ptr<ScrapeProgressState> m_progress;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    Kind m_kind;
    std::expected<ScrapeRunResult, GenericData::Error> m_result = std::unexpected(GenericData::Error("The scrape did not run"));
};

} // namespace RetroManager