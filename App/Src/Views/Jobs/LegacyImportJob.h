#pragma once

#include <memory>
#include <string>

#include "Application/GDEJob.h"
#include "Import/Legacy/LegacyImportRequest.h"
#include "Import/Legacy/LegacyImportRunner.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Import Legacy Project as a job under the progress dialog: each Step runs slices of the LegacyImportRunner for about the budget. Cancel removes
// what was written at once (the runner does not step a cancelled job again), so a cancelled job never leaves a project folder.
// It needs no open project, so it is a plain GDEJob and not a RetroRunnerJob.
class LegacyImportJob : public GenericData::GDEJob
{
public:
    LegacyImportJob(LegacyImportRequest request, const RetroSystemTable& table);
    ~LegacyImportJob() override;

    GenericData::GDEJobStep Step(std::chrono::milliseconds budget) override;
    std::string Label() const override { return m_runner.Label(); }
    float Progress() const override { return static_cast<float>(m_runner.Progress()); }
    void Cancel() override;

    [[nodiscard]] const LegacyImportRunner& Runner() const { return m_runner; }

private:
    LegacyImportRunner m_runner;
};

} // namespace RetroManager
