#pragma once

#include <cstdint>
#include <string>

#include "GDTaskGroup.h"
#include "GDWorkerTask.h"
#include "Imaging/MixCompositor.h"
#include "Imaging/MixPlan.h"
#include "Signals.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// Composes one level of a plan on the application's workers, latest request wins: a result of an older request that arrives after a newer one was made
// is dropped. The plan is made on the main thread (it holds no pointers into the model); the worker decodes the files and draws.
//
// Main thread only. Destroying the object drops what is running (the task finishes on its own, its result is not delivered).
class RetroMixComposeRun : public GenericData::SignalReceiver
{
public:
    explicit RetroMixComposeRun(GenericData::GDEApplication& application);
    ~RetroMixComposeRun() override;
    RetroMixComposeRun(const RetroMixComposeRun&) = delete;
    RetroMixComposeRun& operator=(const RetroMixComposeRun&) = delete;

    // Starts composing `levelIndex` of the plan; the result of an earlier request that is still running will not be delivered. Returns the request number.
    std::uint64_t Request(MixPlan plan, int levelIndex, MixComposeOptions options);
    // Forgets what is running: nothing is delivered until the next Request.
    void Cancel();
    // A request is on its way (its result has not been delivered or dropped yet).
    [[nodiscard]] bool IsRunning() const { return m_group.OutstandingCount() != 0; }
    [[nodiscard]] std::uint64_t Latest() const { return m_latest; }

    // The result of the latest request.
    GenericData::Signal<std::uint64_t, const MixComposeResult&> Composed;
    // The latest request could not be composed (the text says why: a file that cannot be decoded, ...).
    GenericData::Signal<std::uint64_t, const std::string&> Failed;

private:
    class Task;
    void OnTaskFinished(GenericData::GDWorkerTask& task);

    GenericData::GDEApplication& m_application;
    GenericData::GDTaskGroup m_group;
    std::uint64_t m_latest = 0;
};

} // namespace RetroManager
