#pragma once

#include <atomic>
#include <expected>
#include <memory>
#include <string>

#include "Error.h"
#include "GDTaskGroup.h"
#include "GDWorkerTask.h"
#include "Scraper/Metadata/MetadataProgress.h"
#include "Scraper/Metadata/MetadataRunResult.h"
#include "Scraper/Metadata/MetadataRunner.h"
#include "Scraper/Metadata/MetadataSnapshot.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// Scrape Metadata (MetadataRunTask) under the progress dialog: games done of the games of the run, what was found, the requests and the ScreenScraper
// status. Cancel stops the run promptly and the job ends when the task has been delivered, which gives the result of the games looked at so far; the
// project is not touched by the job: the command that started it applies the result. Main thread only.
class MetadataRunJob : public RetroRunnerJob
{
public:
    MetadataRunJob(GenericData::GDEApplication& application, std::shared_ptr<ScrapeServices> services, std::shared_ptr<const MetadataSnapshot> snapshot,
                   MetadataRunOptions options, std::string command);
    ~MetadataRunJob() override;

    std::string Label() const override;
    float Progress() const override;
    void Cancel() override;

    // True when the run returned a result (also after a cancel); false when it could not run (see Error) or the job was dropped.
    [[nodiscard]] bool HasResult() const { return m_hasResult; }
    [[nodiscard]] const MetadataRunResult& Result() const { return m_result; }
    [[nodiscard]] const std::string& Error() const { return m_error; }

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;
    std::string CancelledText() const override;

private:
    void OnTaskFinished(GenericData::GDWorkerTask& task);

    GenericData::GDEApplication& m_application;
    std::shared_ptr<ScrapeServices> m_services;
    std::shared_ptr<const MetadataSnapshot> m_snapshot;
    MetadataRunOptions m_options;
    std::shared_ptr<MetadataProgress> m_progress;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    GenericData::GDTaskGroup m_group;
    MetadataRunResult m_result;
    std::string m_error;
    bool m_hasResult = false;
};

} // namespace RetroManager
