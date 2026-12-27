#include "Views/Jobs/LaunchBoxDownloadJob.h"

#include <format>

#include "Application/GDEApplication.h"
#include "Browser/BrowserFormat.h"
#include "GDWorkerPool.h"
#include "Scraper/LaunchBox/LaunchBoxDownloadTask.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexTask.h"

namespace RetroManager
{

using namespace GenericData;

LaunchBoxDownloadJob::LaunchBoxDownloadJob(GDEApplication& application, std::shared_ptr<GDHttpClient> http, std::filesystem::path folder, std::string command)
    : RetroRunnerJob(std::move(command)),
      m_application(application),
      m_http(std::move(http)),
      m_folder(std::move(folder)),
      m_progress(std::make_shared<LaunchBoxProgress>()),
      m_cancel(std::make_shared<std::atomic<bool>>(false))
{
}

LaunchBoxDownloadJob::~LaunchBoxDownloadJob()
{
    DestroyRunner();
}

void LaunchBoxDownloadJob::StartRunner()
{
    m_group.TaskFinished.Connect(this, &LaunchBoxDownloadJob::OnTaskFinished);
    m_progress->Set(LaunchBoxPhase::Downloading);
    m_application.Workers().Submit(std::make_unique<LaunchBoxDownloadTask>(m_http, m_folder, m_progress, m_cancel), &m_group);
}

void LaunchBoxDownloadJob::StartIndex()
{
    m_progress->Set(LaunchBoxPhase::LoadingIndex);
    m_application.Workers().Submit(std::make_unique<LaunchBoxImageIndexTask>(m_folder, m_progress, m_cancel), &m_group);
}

std::string LaunchBoxDownloadJob::Label() const
{
    const std::uint64_t done = m_progress->Done();
    const std::uint64_t total = m_progress->Total();
    const std::string amount = total != 0 ? std::format("{} of {}", BrowserFormat::Size(done), BrowserFormat::Size(total)) : BrowserFormat::Size(done);
    switch (m_progress->Phase())
    {
    case LaunchBoxPhase::Downloading:
        return "Downloading the LaunchBox data: " + amount;
    case LaunchBoxPhase::Unpacking:
        return "Unpacking the LaunchBox data: " + amount;
    case LaunchBoxPhase::LoadingIndex:
    case LaunchBoxPhase::ReadingData:
        return "Reading the LaunchBox data to build its index: " + amount;
    case LaunchBoxPhase::SavingIndex:
        return "Saving the LaunchBox index";
    default:
        return Command();
    }
}

float LaunchBoxDownloadJob::Progress() const
{
    const std::uint64_t total = m_progress->Total();
    return total != 0 ? static_cast<float>(static_cast<double>(m_progress->Done()) / static_cast<double>(total)) : -1.0f;
}

void LaunchBoxDownloadJob::Cancel()
{
    if (!IsFinished() && !m_group.IsCancelled() && m_group.OutstandingCount() != 0)
    {
        CancelRunner();
        LogCancelled();
        return;
    }
    RetroRunnerJob::Cancel();
}

void LaunchBoxDownloadJob::CancelRunner()
{
    *m_cancel = true;
}

void LaunchBoxDownloadJob::DestroyRunner()
{
    *m_cancel = true;
    m_group.Cancel();
}

std::string LaunchBoxDownloadJob::CancelledText() const
{
    return "cancelled; the LaunchBox data that was there before is unchanged";
}

void LaunchBoxDownloadJob::OnTaskFinished(GDWorkerTask& task)
{
    if (auto* download = dynamic_cast<LaunchBoxDownloadTask*>(&task))
    {
        if (task.GetState() == GDWorkerTask::State::Succeeded && download->Succeeded())
        {
            m_downloaded = true;
            m_zipBytes = download->Result().zipBytes;
            StartIndex();
            return;
        }
        m_error = task.GetState() == GDWorkerTask::State::Failed ? "the download failed: " + task.FailureMessage()
                  : download->WasCancelled()                     ? std::string("cancelled")
                                                                 : download->Error();
        MarkFinished();
        return;
    }
    auto& index = static_cast<LaunchBoxImageIndexTask&>(task);
    if (task.GetState() == GDWorkerTask::State::Succeeded && index.Index() != nullptr)
    {
        m_indexed = true;
        m_saveProblem = index.SaveProblem();
    }
    else
    {
        m_error = task.GetState() == GDWorkerTask::State::Failed ? "building the index failed: " + task.FailureMessage()
                  : index.WasCancelled()                         ? std::string("cancelled")
                                                                 : index.Error();
    }
    MarkFinished();
}

} // namespace RetroManager