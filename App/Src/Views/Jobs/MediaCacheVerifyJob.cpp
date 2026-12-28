#include "Views/Jobs/MediaCacheVerifyJob.h"

#include "Application/GDEApplication.h"
#include "GDWorkerPool.h"
#include "Scraper/Media/MediaCacheVerifyTask.h"

namespace RetroManager
{

using namespace GenericData;

MediaCacheVerifyJob::MediaCacheVerifyJob(GDEApplication& application, std::filesystem::path cacheRoot, const RetroSystemTable& table, std::string command)
    : RetroRunnerJob(std::move(command)),
      m_application(application),
      m_cacheRoot(std::move(cacheRoot)),
      m_table(table),
      m_cancel(std::make_shared<std::atomic<bool>>(false))
{
}

MediaCacheVerifyJob::~MediaCacheVerifyJob()
{
    DestroyRunner();
}

void MediaCacheVerifyJob::StartRunner()
{
    m_group.TaskFinished.Connect(this, &MediaCacheVerifyJob::OnTaskFinished);
    m_application.Workers().Submit(std::make_unique<MediaCacheVerifyTask>(m_cacheRoot, m_table, m_cancel), &m_group);
}

std::string MediaCacheVerifyJob::Label() const
{
    return *m_cancel ? "Cancelling..." : "Checking the files of the media cache records...";
}

void MediaCacheVerifyJob::Cancel()
{
    // The job ends when the task has been delivered (nothing is removed after a cancel): the dialog shows what it is doing meanwhile.
    if (!IsFinished() && !m_group.IsCancelled() && m_group.OutstandingCount() != 0)
    {
        CancelRunner();
        LogCancelled();
        return;
    }
    RetroRunnerJob::Cancel();
}

void MediaCacheVerifyJob::CancelRunner()
{
    *m_cancel = true;
}

void MediaCacheVerifyJob::DestroyRunner()
{
    // The task may still be running: it stops at its next check and its result is dropped.
    *m_cancel = true;
    m_group.Cancel();
}

std::string MediaCacheVerifyJob::CancelledText() const
{
    return "cancelled; no record was removed";
}

void MediaCacheVerifyJob::OnTaskFinished(GDWorkerTask& task)
{
    auto& verify = static_cast<MediaCacheVerifyTask&>(task);
    if (task.GetState() == GDWorkerTask::State::Succeeded && verify.Result().has_value())
    {
        m_result = *verify.Result();
        m_hasResult = true;
    }
    else if (task.GetState() == GDWorkerTask::State::Succeeded)
        m_error = verify.Result().error().ToString();
    else if (task.GetState() == GDWorkerTask::State::Failed)
        m_error = "the verification failed: " + task.FailureMessage();
    else
        m_error = "the verification was cancelled before it started";
    MarkFinished();
}

} // namespace RetroManager
