#pragma once

#include <atomic>
#include <expected>
#include <memory>

#include "Error.h"
#include "GDWorkerTask.h"
#include "Scraper/Metadata/MetadataProgress.h"
#include "Scraper/Metadata/MetadataRunner.h"
#include "Scraper/Metadata/MetadataSnapshot.h"
#include "Scraper/Scrape/ScrapeServices.h"

namespace RetroManager
{

// Scrape Metadata on a worker thread: connects ScreenScraper (the one network request of the setup; without credentials or login the run reads the stored
// answers and LaunchBox only), then runs the MetadataRunner (blocking, threads of its own). The task owns what it works with; the progress and the cancel
// flag are shared with the job that shows them. Nothing here touches the model. Read the result on the main thread after delivery, then give it to
// MetadataApplier::Apply.
class MetadataRunTask : public GenericData::GDWorkerTask
{
public:
    MetadataRunTask(std::shared_ptr<ScrapeServices> services, std::shared_ptr<const MetadataSnapshot> snapshot, MetadataRunOptions options,
                    std::shared_ptr<MetadataProgress> progress, std::shared_ptr<std::atomic<bool>> cancel);
    void Run() override;

    // The run, or why there is none (the cache is locked by another program, ...). The notes of the services are in front of the run's own notes.
    [[nodiscard]] const std::expected<MetadataRunResult, GenericData::Error>& Result() const { return m_result; }

private:
    std::shared_ptr<ScrapeServices> m_services;
    std::shared_ptr<const MetadataSnapshot> m_snapshot;
    MetadataRunOptions m_options;
    std::shared_ptr<MetadataProgress> m_progress;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    std::expected<MetadataRunResult, GenericData::Error> m_result = std::unexpected(GenericData::Error("Scrape Metadata did not run"));
};

} // namespace RetroManager
