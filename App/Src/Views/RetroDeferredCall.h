#pragma once

#include <memory>

#include "Signals.h"

namespace GenericData
{
class GDMainThreadQueue;
}

namespace RetroManager
{

// "Do this once, on the main thread, after the current work": any number of Request calls before the main queue is drained give one Fired. A burst of
// changes (an undo step with several property changes, a scrape that touches many nodes) so asks for one recomposition. Main thread only; an object that
// is destroyed while a call is waiting drops it.
class RetroDeferredCall : public GenericData::SignalReceiver
{
public:
    explicit RetroDeferredCall(GenericData::GDMainThreadQueue& queue);
    ~RetroDeferredCall() override;
    RetroDeferredCall(const RetroDeferredCall&) = delete;
    RetroDeferredCall& operator=(const RetroDeferredCall&) = delete;

    // Posts the call unless one is waiting already.
    void Request();
    [[nodiscard]] bool IsPending() const;
    // Forgets a waiting call (it runs and does nothing).
    void Cancel();

    // The call, on the main thread.
    GenericData::Signal<> Fired;

private:
    class State;
    class Task;

    GenericData::GDMainThreadQueue& m_queue;
    std::shared_ptr<State> m_state;
};

} // namespace RetroManager
