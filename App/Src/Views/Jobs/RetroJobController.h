#pragma once

#include <string>

#include "Application/GDEJob.h"
#include "Hashing/HashGamesTypes.h"
#include "Import/ImportRequest.h"
#include "Signals.h"

namespace GenericData
{
class GDDocument;
class GDEEditorApplication;
} // namespace GenericData

namespace RetroManager
{

class RetroRunnerJob;

// Starts the import and hash commands as jobs and keeps the rule that only one of them runs at a time (they all change the project in
// one transaction at their end, and the command stack is held while that happens). The commands ask IsBusy() for their enabled state, so
// they are disabled while a job runs; editing the project stays possible (the job works on a snapshot and checks everything again when it
// applies its changes).
//
// When the current document is about to close (or be replaced) the running job is cancelled and its service dropped at once, so nothing
// holds the document or the command stack afterwards.
class RetroJobController : public GenericData::SignalReceiver
{
public:
    explicit RetroJobController(GenericData::GDEEditorApplication& editor);
    ~RetroJobController() override;
    RetroJobController(const RetroJobController&) = delete;
    RetroJobController& operator=(const RetroJobController&) = delete;

    // True while an import or hash job runs.
    bool IsBusy() const { return m_job != nullptr; }
    // The running job, or null.
    RetroRunnerJob* Job() const { return m_job; }

    // Starts the command on the current document; false (with a logged reason) when a job runs, no project is open or the system table is
    // missing. `command` is the label of the job ("Import Data").
    bool StartImport(ImportRequest request, std::string command);
    bool StartHash(HashGamesRequest request, std::string command);

    // The state of IsBusy changed.
    GenericData::Signal<> BusyChanged;

private:
    bool CanStart(GenericData::GDDocument*& document) const;
    void Adopt(GenericData::GDEJob* job);
    void OnJobFinished(GenericData::GDEJob* job, bool cancelled);
    void OnDocumentClosing(GenericData::GDDocument& document);

    GenericData::GDEEditorApplication& m_editor;
    RetroRunnerJob* m_job = nullptr;
};

} // namespace RetroManager
