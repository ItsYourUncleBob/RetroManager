#include "Views/Jobs/SourceGameListJob.h"

#include <chrono>

namespace RetroManager
{

using namespace GenericData;

SourceGameListJob::SourceGameListJob(SourceGameListSnapshot snapshot) : m_runner(std::move(snapshot)) {}

SourceGameListJob::~SourceGameListJob() = default;

GDEJobStep SourceGameListJob::Step(std::chrono::milliseconds budget)
{
    const auto end = std::chrono::steady_clock::now() + budget;
    do
    {
        if (m_runner.Step() != SourceGameListRunner::State::Running)
            return GDEJobStep::Done;
        ProgressChanged.Emit(Progress());
    } while (std::chrono::steady_clock::now() < end);
    return GDEJobStep::Continue;
}

void SourceGameListJob::Cancel()
{
    GDEJob::Cancel();
    m_runner.Cancel();
    // The runner lists what was not reached on its next Step; the job runner will not step a cancelled job again.
    (void)m_runner.Step();
}

} // namespace RetroManager
