#pragma once

#include <string>
#include <string_view>

#include "Dialogs/GDEDialog.h"
#include "GameLists/SourceGameListSnapshot.h"
#include "Signals.h"

namespace GenericData
{
class GDEEditorApplication;
class GDEJob;
class GDEMenuModel;
class GDEMessageDialog;
class GDEProgressDialog;
} // namespace GenericData

namespace RetroManager
{

class RetroServiceCommands;
class SourceGameListJob;

// The command "Retro.WriteGamelistToSource" ("Write Gamelist To Source", Collection menu beside the import commands, and the context menu of a
// folder source): writes a gamelist.xml for each system of the selected folder source (every folder source when none is selected) into the source's
// roms folder, from the project's games of that source (SourceGameListWriter). It asks first (a message dialog: the systems, games, folders, and
// that gamelist.xml files that are there are replaced, the first one being copied to gamelist.xml.bak), then runs as a job under the progress dialog
// (Cancel stops before the next system) and writes the report to the Output panel. The project is not modified: no undo step, not dirty. A disk-image
// source is never written: the command is disabled while only image sources are selected (DisabledReason says why).
class RetroSourceGameListCommands : public GenericData::SignalReceiver
{
public:
    static constexpr std::string_view WriteGamelistToSourceId = "Retro.WriteGamelistToSource";
    static constexpr std::string_view FolderSourceClassName = "RetroFolderSource";

    RetroSourceGameListCommands(GenericData::GDEEditorApplication& editor, RetroServiceCommands& services);
    ~RetroSourceGameListCommands() override;
    RetroSourceGameListCommands(const RetroSourceGameListCommands&) = delete;
    RetroSourceGameListCommands& operator=(const RetroSourceGameListCommands&) = delete;

    // The entry of the "Collection" menu.
    void BuildMenu(GenericData::GDEMenuModel& model) const;

    // Takes the snapshot for the selection and asks. Nothing starts until the question is answered Yes.
    void WriteGamelistToSource();
    [[nodiscard]] bool CanWriteGamelistToSource() const;
    // Why the command is disabled for the selection (an image source), or an empty string.
    [[nodiscard]] std::string DisabledReason() const;

    // The open question, the progress dialog, and whether a write runs.
    [[nodiscard]] GenericData::GDEMessageDialog* Question() const { return m_question; }
    [[nodiscard]] GenericData::GDEProgressDialog* Progress() const { return m_progress; }
    [[nodiscard]] bool IsWriting() const { return m_job != nullptr; }

private:
    void OnQuestionAnswered(GenericData::GDEDialogResult result);
    void OnProgressClosed(GenericData::GDEDialogResult result);
    void OnJobFinished(GenericData::GDEJob* job, bool cancelled);
    void Start();

    GenericData::GDEEditorApplication& m_editor;
    RetroServiceCommands& m_services;
    GenericData::GDEMessageDialog* m_question = nullptr;
    GenericData::GDEProgressDialog* m_progress = nullptr;
    SourceGameListJob* m_job = nullptr; // owned by the job runner
    SourceGameListSnapshot m_snapshot;
};

} // namespace RetroManager
