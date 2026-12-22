#pragma once

#include <memory>
#include <string>

#include "Application/GDEJob.h"
#include "Browser/BrowserTaskState.h"

namespace RetroManager
{

// Shows a worker task of the image browser (an export, the search index) in the status bar: its label, its progress (from the shared
// state the task advances) and Cancel (sets the state's cancel flag, which the task polls). The job only watches: the task is submitted
// by the panel, which also receives its result; the job ends when the task says it is finished or the flag was set.
class RetroProgressJob : public GenericData::GDEJob
{
public:
    RetroProgressJob(std::string label, std::shared_ptr<BrowserTaskState> state);
    ~RetroProgressJob() override;

    GenericData::GDEJobStep Step(std::chrono::milliseconds budget) override;
    std::string Label() const override { return m_label; }
    float Progress() const override { return m_state->Fraction(); }
    void Cancel() override;

private:
    std::string m_label;
    std::shared_ptr<BrowserTaskState> m_state;
    float m_lastReported = -2.0f;
};

} // namespace RetroManager
