#include "Views/Jobs/RetroProgressJob.h"

namespace RetroManager
{

using namespace GenericData;

RetroProgressJob::RetroProgressJob(std::string label, std::shared_ptr<BrowserTaskState> state) : m_label(std::move(label)), m_state(std::move(state)) {}

RetroProgressJob::~RetroProgressJob() = default;

GDEJobStep RetroProgressJob::Step(std::chrono::milliseconds budget)
{
    (void)budget;
    if (m_state->finished.load() || m_state->cancel.load())
        return GDEJobStep::Done;
    const float fraction = m_state->Fraction();
    if (fraction != m_lastReported)
    {
        m_lastReported = fraction;
        ProgressChanged.Emit(fraction);
    }
    return GDEJobStep::Waiting;
}

void RetroProgressJob::Cancel()
{
    m_state->cancel = true;
    GDEJob::Cancel();
}

} // namespace RetroManager
