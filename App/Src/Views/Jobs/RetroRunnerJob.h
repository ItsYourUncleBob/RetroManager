#pragma once

#include <string>

#include "Application/GDEJob.h"
#include "Import/ImportProgress.h"

namespace RetroManager
{

// The common part of the jobs that show an asynchronous service (ImportRunner, HashGamesRunner) under the progress dialog: the label (what
// the command is doing), the progress, cancel, and the end of the job when the service has finished. The service does its own work on
// the worker pool and the main thread queue; the job only starts it, follows it and ends with it.
//
// Main thread only. The derived class owns the runner and creates it in StartRunner (so the project is snapshotted when the job really
// starts).
class RetroRunnerJob : public GenericData::GDEJob
{
public:
    explicit RetroRunnerJob(std::string command);
    ~RetroRunnerJob() override;

    // The first call starts the service; Waiting until it has finished, then Done.
    GenericData::GDEJobStep Step(std::chrono::milliseconds budget) override;
    // The command ("Import Data") while it starts, then the phase ("Reading snes in Share Folder"): the dialog shows the command as its
    // title and this as its status.
    std::string Label() const override;
    // Done / total of the current phase; below 0 when unknown.
    float Progress() const override;
    // Cancels the service (the project stays as it was) and ends the job.
    void Cancel() override;

    // Drops the service now, undoing a half-done apply, and ends the job: for a document that is about to be closed.
    void Abandon();
    // The command's name ("Import Data").
    const std::string& Command() const { return m_command; }
    // True once the service has finished (also after Abandon).
    bool IsFinished() const { return m_finished; }
    // True after Cancel or Abandon.
    bool WasCancelled() const { return IsCancelled(); }

protected:
    // Creates the service, connects the slots OnProgress / OnServiceFinished and starts it. The service may finish from inside this call.
    virtual void StartRunner() = 0;
    virtual void CancelRunner() = 0;
    virtual void DestroyRunner() = 0;
    // The service's slots.
    void OnProgress(const ImportProgress& progress);
    // The derived class calls this from its Finished slot after logging.
    void MarkFinished();
    // Writes the "cancelled" line once ("<command>: " and CancelledText()).
    void LogCancelled();
    // What the line after the command says: the project was not changed, for the jobs that change nothing until they end.
    virtual std::string CancelledText() const;

private:
    std::string m_command;
    std::string m_phase;
    float m_fraction = -1.0f;
    bool m_started = false;
    bool m_finished = false;
    bool m_cancelLogged = false;
};

} // namespace RetroManager
