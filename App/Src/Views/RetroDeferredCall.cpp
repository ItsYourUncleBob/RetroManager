#include "Views/RetroDeferredCall.h"

#include "GDMainThreadQueue.h"

namespace RetroManager
{

using namespace GenericData;

// Shared between the object and the task in the queue; the owner is read and written on the main thread only.
class RetroDeferredCall::State
{
public:
    RetroDeferredCall* owner = nullptr;
    bool pending = false;
};

class RetroDeferredCall::Task : public GDMainThreadTask
{
public:
    explicit Task(std::shared_ptr<State> state) : m_state(std::move(state)) {}
    void RunOnMain() override
    {
        if (m_state->owner == nullptr || !m_state->pending)
            return;
        m_state->pending = false;
        m_state->owner->Fired.Emit();
    }

private:
    std::shared_ptr<State> m_state;
};

RetroDeferredCall::RetroDeferredCall(GDMainThreadQueue& queue) : m_queue(queue), m_state(std::make_shared<State>())
{
    m_state->owner = this;
}

RetroDeferredCall::~RetroDeferredCall()
{
    m_state->owner = nullptr;
}

void RetroDeferredCall::Request()
{
    if (m_state->pending)
        return;
    m_state->pending = true;
    m_queue.Post(std::make_unique<Task>(m_state));
}

bool RetroDeferredCall::IsPending() const
{
    return m_state->pending;
}

void RetroDeferredCall::Cancel()
{
    m_state->pending = false;
}

} // namespace RetroManager
