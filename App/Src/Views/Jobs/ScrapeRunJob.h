#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "GDTaskGroup.h"
#include "GDWorkerTask.h"
#include "Scraper/Scrape/ScrapeEngineOptions.h"
#include "Scraper/Scrape/ScrapeProgressState.h"
#include "Scraper/Scrape/ScrapeRunTask.h"
#include "Scraper/Scrape/ScrapeResult.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// A scrape (ScrapeRunTask: ScreenScraper is connected, then the engine runs on threads of its own) under the progress dialog: images done of
// total, the game last finished, the counts, the bytes and the ScreenScraper status. Cancel stops the engine promptly and the job ends when
// the task has been delivered, which gives the results of what was done (the cache holds the files); the project is not touched by the job:
// the command that started it applies the results. Main thread only.
class ScrapeRunJob : public RetroRunnerJob
{
public:
    ScrapeRunJob(GenericData::GDEApplication& application, std::shared_ptr<ScrapeServices> services, std::shared_ptr<const ScrapeSnapshot> snapshot,
                 ScrapeEngineOptions options, std::string command, ScrapeRunTask::Kind kind = ScrapeRunTask::Kind::Scrape);
    ~ScrapeRunJob() override;

    std::string Label() const override;
    float Progress() const override;
    void Cancel() override;

    // True when the engine ran and returned its results (also after a cancel); false when it could not run (see Error) or the job was dropped.
    [[nodiscard]] bool HasResult() const { return m_hasResult; }
    [[nodiscard]] const ScrapeRunResult& Result() const { return m_result; }
    [[nodiscard]] const std::string& Error() const { return m_error; }
    [[nodiscard]] const std::shared_ptr<ScrapeServices>& Services() const { return m_services; }
    [[nodiscard]] const ScrapeSnapshot& Snapshot() const { return *m_snapshot; }

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;
    std::string CancelledText() const override;

private:
    void OnTaskFinished(GenericData::GDWorkerTask& task);

    GenericData::GDEApplication& m_application;
    std::shared_ptr<ScrapeServices> m_services;
    std::shared_ptr<const ScrapeSnapshot> m_snapshot;
    ScrapeEngineOptions m_options;
    ScrapeRunTask::Kind m_kind;
    std::shared_ptr<ScrapeProgressState> m_progress;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    GenericData::GDTaskGroup m_group;
    ScrapeRunResult m_result;
    std::string m_error;
    bool m_hasResult = false;
};

} // namespace RetroManager