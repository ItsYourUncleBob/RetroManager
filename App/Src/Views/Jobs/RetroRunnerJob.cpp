#include "Views/Jobs/RetroRunnerJob.h"

#include "Log.h"

namespace RetroManager
{

using namespace GenericData;

RetroRunnerJob::RetroRunnerJob(std::string command) : m_command(std::move(command)) {}

RetroRunnerJob::~RetroRunnerJob() = default;

GDEJobStep RetroRunnerJob::Step(std::chrono::milliseconds budget)
{
    (void)budget;
    if (!m_started)
    {
        m_started = true;
        StartRunner();
    }
    return m_finished ? GDEJobStep::Done : GDEJobStep::Waiting;
}

std::string RetroRunnerJob::Label() const
{
    return m_phase.empty() ? m_command : m_phase;
}

float RetroRunnerJob::Progress() const
{
    return m_fraction;
}

void RetroRunnerJob::Cancel()
{
    if (!m_finished)
    {
        CancelRunner();
        LogCancelled();
    }
    GDEJob::Cancel();
}

void RetroRunnerJob::Abandon()
{
    if (m_started && !m_finished)
        LogCancelled();
    DestroyRunner();
    m_finished = true;
    GDEJob::Cancel();
}

void RetroRunnerJob::LogCancelled()
{
    if (m_cancelLogged)
        return;
    m_cancelLogged = true;
    Log::Info() << m_command << ": " << CancelledText();
}

std::string RetroRunnerJob::CancelledText() const
{
    return "cancelled; the project was not changed";
}

void RetroRunnerJob::OnProgress(const ImportProgress& progress)
{
    m_phase = progress.label;
    m_fraction = progress.total != 0 ? static_cast<float>(static_cast<double>(progress.done) / static_cast<double>(progress.total)) : -1.0f;
    ProgressChanged.Emit(m_fraction);
}

void RetroRunnerJob::MarkFinished()
{
    m_finished = true;
    Wake();
}

} // namespace RetroManager
