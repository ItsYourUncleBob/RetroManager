#pragma once

#include "Application/GDEJob.h"
#include "GameLists/SourceGameListRunner.h"

namespace RetroManager
{

// Write Gamelist To Source as a job under the progress dialog: each Step writes the game lists of whole systems for about the budget. The project
// is not touched, so it is a plain GDEJob. Cancel stops before the next system.
class SourceGameListJob : public GenericData::GDEJob
{
public:
    explicit SourceGameListJob(SourceGameListSnapshot snapshot);
    ~SourceGameListJob() override;

    GenericData::GDEJobStep Step(std::chrono::milliseconds budget) override;
    std::string Label() const override { return m_runner.Label(); }
    float Progress() const override { return static_cast<float>(m_runner.Progress()); }
    void Cancel() override;

    [[nodiscard]] const SourceGameListRunner& Runner() const { return m_runner; }

private:
    SourceGameListRunner m_runner;
};

} // namespace RetroManager
