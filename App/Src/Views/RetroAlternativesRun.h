#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "GDTaskGroup.h"
#include "GDWorkerTask.h"
#include "Scraper/Cache/MediaRecord.h"
#include "Scraper/Scrape/ScrapeEngineOptions.h"
#include "Scraper/Scrape/ScrapeProgressState.h"
#include "Scraper/Scrape/ScrapeResult.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"
#include "Signals.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// One fetch of alternatives on the application's workers (a ScrapeRunTask of the alternatives kind: ScreenScraper is connected on the worker, then the
// engine fetches every candidate of the slot's chain into the cache; the project is never changed). The pictures are reported on the main thread as
// they arrive: the sink the engine calls is posted to the application's main queue, and `Added` is emitted from there, in the order they came.
//
// Main thread only. Cancel stops the engine at its next check; `Finished` comes when the task has been delivered (always after the last `Added`),
// which is also when the cache lock is free again. Destroying the object cancels the task and drops its result.
class RetroAlternativesRun : public GenericData::SignalReceiver
{
public:
    explicit RetroAlternativesRun(GenericData::GDEApplication& application);
    ~RetroAlternativesRun() override;
    RetroAlternativesRun(const RetroAlternativesRun&) = delete;
    RetroAlternativesRun& operator=(const RetroAlternativesRun&) = delete;

    // Submits the run; nothing happens when one is running already.
    void Start(std::shared_ptr<ScrapeServices> services, std::shared_ptr<const ScrapeSnapshot> snapshot, ScrapeEngineOptions options);
    // Asks the run to stop; `Finished` follows.
    void Cancel();

    // From Start until Finished.
    [[nodiscard]] bool IsRunning() const { return m_running; }
    [[nodiscard]] bool WasCancelled() const { return m_cancelRequested; }
    // True when the engine ran and returned its results (also after a cancel); else Error() says why not.
    [[nodiscard]] bool HasResult() const { return m_hasResult; }
    [[nodiscard]] const ScrapeRunResult& Result() const { return m_result; }
    [[nodiscard]] const std::string& Error() const { return m_error; }
    // A copy of the run's counters and of the ScreenScraper status.
    [[nodiscard]] ScrapeProgressState::View Progress() const;

    // A picture was added to the cache (main thread).
    GenericData::Signal<const MediaRecord&> Added;
    // The task was delivered; the result (or the error) can be read.
    GenericData::Signal<> Finished;

private:
    class Mailbox;
    class Sink;
    class Arrival;
    void OnTaskFinished(GenericData::GDWorkerTask& task);
    void Drain();

    GenericData::GDEApplication& m_application;
    std::shared_ptr<Mailbox> m_mailbox;
    std::shared_ptr<Sink> m_sink;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    GenericData::GDTaskGroup m_group;
    ScrapeRunResult m_result;
    std::string m_error;
    bool m_hasResult = false;
    bool m_running = false;
    bool m_cancelRequested = false;
};

} // namespace RetroManager
