#include "Views/RetroAlternativesRun.h"

#include <mutex>

#include "Application/GDEApplication.h"
#include "GDMainThreadQueue.h"
#include "GDWorkerPool.h"
#include "Scraper/Scrape/ScrapeRunTask.h"

namespace RetroManager
{

using namespace GenericData;

// The pictures the workers added, waiting for the main thread. `owner` is read and written on the main thread only: the task that delivers to it
// runs there too, so an owner that was destroyed has set it to null first.
class RetroAlternativesRun::Mailbox
{
public:
    void Push(const MediaRecord& record)
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        m_records.push_back(record);
    }
    std::vector<MediaRecord> Take()
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        std::vector<MediaRecord> taken;
        taken.swap(m_records);
        return taken;
    }
    RetroAlternativesRun* owner = nullptr;

private:
    std::mutex m_mutex;
    std::vector<MediaRecord> m_records;
};

// Runs on the main thread: tells the owner (when it is still there) that pictures are waiting.
class RetroAlternativesRun::Arrival : public GDMainThreadTask
{
public:
    explicit Arrival(std::shared_ptr<Mailbox> mailbox) : m_mailbox(std::move(mailbox)) {}
    void RunOnMain() override
    {
        if (m_mailbox->owner != nullptr)
            m_mailbox->owner->Drain();
    }

private:
    std::shared_ptr<Mailbox> m_mailbox;
};

// The sink the engine reports to: the counters of the progress dialog's sink, plus the pictures, posted to the main thread.
class RetroAlternativesRun::Sink : public ScrapeProgressState
{
public:
    Sink(std::shared_ptr<Mailbox> mailbox, GDMainThreadQueue& queue) : m_mailbox(std::move(mailbox)), m_queue(queue) {}
    void OnAlternativeAdded(const MediaRecord& record) override
    {
        m_mailbox->Push(record);
        m_queue.Post(std::make_unique<Arrival>(m_mailbox));
    }

private:
    std::shared_ptr<Mailbox> m_mailbox;
    GDMainThreadQueue& m_queue;
};

RetroAlternativesRun::RetroAlternativesRun(GDEApplication& application)
    : m_application(application), m_mailbox(std::make_shared<Mailbox>()), m_cancel(std::make_shared<std::atomic<bool>>(false))
{
    m_mailbox->owner = this;
    m_group.TaskFinished.Connect(this, &RetroAlternativesRun::OnTaskFinished);
}

RetroAlternativesRun::~RetroAlternativesRun()
{
    m_mailbox->owner = nullptr;
    *m_cancel = true;
    m_group.Cancel();
}

void RetroAlternativesRun::Start(std::shared_ptr<ScrapeServices> services, std::shared_ptr<const ScrapeSnapshot> snapshot, ScrapeEngineOptions options)
{
    if (m_running)
        return;
    m_running = true;
    m_cancelRequested = false;
    m_hasResult = false;
    m_error.clear();
    *m_cancel = false;
    m_sink = std::make_shared<Sink>(m_mailbox, m_application.MainQueue());
    m_application.Workers().Submit(std::make_unique<ScrapeRunTask>(std::move(services), std::move(snapshot), options, m_sink, m_cancel, ScrapeRunTask::Kind::Alternatives),
                                   &m_group);
}

void RetroAlternativesRun::Cancel()
{
    if (!m_running)
        return;
    m_cancelRequested = true;
    *m_cancel = true;
}

ScrapeProgressState::View RetroAlternativesRun::Progress() const
{
    return m_sink != nullptr ? m_sink->Get() : ScrapeProgressState::View{};
}

void RetroAlternativesRun::Drain()
{
    for (const MediaRecord& record : m_mailbox->Take())
        Added.Emit(record);
}

void RetroAlternativesRun::OnTaskFinished(GDWorkerTask& task)
{
    Drain();
    auto& runTask = static_cast<ScrapeRunTask&>(task);
    if (task.GetState() == GDWorkerTask::State::Succeeded && runTask.Result().has_value())
    {
        m_result = *runTask.Result();
        m_hasResult = true;
    }
    else if (task.GetState() == GDWorkerTask::State::Succeeded)
        m_error = std::string(runTask.Result().error().Message());
    else if (task.GetState() == GDWorkerTask::State::Failed)
        m_error = "the search failed: " + task.FailureMessage();
    else
        m_error = "the search was cancelled before it started";
    m_running = false;
    Finished.Emit();
}

} // namespace RetroManager
