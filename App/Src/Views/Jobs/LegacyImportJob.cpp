#include "Views/Jobs/LegacyImportJob.h"

#include <chrono>

namespace RetroManager
{

using namespace GenericData;

LegacyImportJob::LegacyImportJob(LegacyImportRequest request, const RetroSystemTable& table) : m_runner(std::move(request), table) {}

LegacyImportJob::~LegacyImportJob() = default;

GDEJobStep LegacyImportJob::Step(std::chrono::milliseconds budget)
{
    const auto end = std::chrono::steady_clock::now() + budget;
    do
    {
        if (m_runner.Step() != LegacyImportRunner::State::Running)
            return GDEJobStep::Done;
        ProgressChanged.Emit(Progress());
    } while (std::chrono::steady_clock::now() < end);
    return GDEJobStep::Continue;
}

void LegacyImportJob::Cancel()
{
    GDEJob::Cancel();
    m_runner.Cancel();
    // The runner removes what it wrote on its next Step; the job runner will not step a cancelled job again.
    (void)m_runner.Step();
}

} // namespace RetroManager
