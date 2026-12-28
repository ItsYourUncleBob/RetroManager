#include "Views/RetroMixComposeRun.h"

#include <expected>

#include "Application/GDEApplication.h"
#include "GDWorkerPool.h"

namespace RetroManager
{

using namespace GenericData;

class RetroMixComposeRun::Task : public GDWorkerTask
{
public:
    Task(std::uint64_t number, MixPlan plan, int levelIndex, MixComposeOptions options)
        : m_number(number), m_plan(std::move(plan)), m_levelIndex(levelIndex), m_options(options)
    {
    }

    void Run() override
    {
        m_result = MixCompositor::ComposeLevel(m_plan, m_levelIndex, m_options);
    }

    [[nodiscard]] std::uint64_t Number() const { return m_number; }
    [[nodiscard]] const std::expected<MixComposeResult, Error>& Result() const { return m_result; }

private:
    std::uint64_t m_number;
    MixPlan m_plan;
    int m_levelIndex;
    MixComposeOptions m_options;
    std::expected<MixComposeResult, Error> m_result = std::unexpected(Error("not composed"));
};

RetroMixComposeRun::RetroMixComposeRun(GDEApplication& application) : m_application(application)
{
    m_group.TaskFinished.Connect(this, &RetroMixComposeRun::OnTaskFinished);
}

RetroMixComposeRun::~RetroMixComposeRun() = default;

std::uint64_t RetroMixComposeRun::Request(MixPlan plan, int levelIndex, MixComposeOptions options)
{
    ++m_latest;
    m_application.Workers().Submit(std::make_unique<Task>(m_latest, std::move(plan), levelIndex, options), &m_group);
    return m_latest;
}

void RetroMixComposeRun::Cancel()
{
    ++m_latest;
}

void RetroMixComposeRun::OnTaskFinished(GDWorkerTask& task)
{
    auto& compose = static_cast<Task&>(task);
    if (compose.Number() != m_latest || task.GetState() != GDWorkerTask::State::Succeeded)
        return;
    if (compose.Result().has_value())
        Composed.Emit(compose.Number(), *compose.Result());
    else
        Failed.Emit(compose.Number(), std::string(compose.Result().error().Message()));
}

} // namespace RetroManager
