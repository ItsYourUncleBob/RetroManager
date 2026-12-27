#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "GDTaskGroup.h"
#include "GDWorkerTask.h"
#include "Scraper/Scrape/ScrapeProgressState.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"
#include "Scraper/Scrape/ScreenScraperCacheFill.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// The ScreenScraper cache fill (ScreenScraperCacheFillTask) under the progress dialog: games asked about of the games to ask about, the
// counts and the ScreenScraper status. Cancel stops it at once and the job ends when the task has been delivered; what the shards learned
// is saved by the fill and is not asked again by the next run. Main thread only.
class ScreenScraperCacheFillJob : public RetroRunnerJob
{
public:
    ScreenScraperCacheFillJob(GenericData::GDEApplication& application, std::shared_ptr<ScrapeServices> services, std::shared_ptr<const ScrapeSnapshot> snapshot,
                              ScreenScraperCacheFillOptions options, std::string command);
    ~ScreenScraperCacheFillJob() override;

    std::string Label() const override;
    float Progress() const override;
    void Cancel() override;

    [[nodiscard]] bool HasResult() const { return m_hasResult; }
    [[nodiscard]] const ScreenScraperCacheFillResult& Result() const { return m_result; }
    [[nodiscard]] const std::string& Error() const { return m_error; }
    [[nodiscard]] const std::shared_ptr<ScrapeServices>& Services() const { return m_services; }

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
    ScreenScraperCacheFillOptions m_options;
    std::shared_ptr<ScrapeProgressState> m_progress;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    GenericData::GDTaskGroup m_group;
    ScreenScraperCacheFillResult m_result;
    std::string m_error;
    bool m_hasResult = false;
};

} // namespace RetroManager