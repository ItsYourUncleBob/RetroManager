#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "Dialogs/GDEDialog.h"
#include "Hashing/ChecksumPlan.h"
#include "Signals.h"

namespace GenericData
{
class GDEEditorApplication;
class GDEMessageDialog;
} // namespace GenericData

namespace RetroManager
{

class RetroChecksumPreviewDialog;
class RetroFilesSource;
class RetroRunnerJob;
class RetroServiceCommands;

// Write Missing Checksums to Source (Retro.WriteMissingChecksums), on one selected source: a job reads the game lists, the preview
// dialog shows what would be filled, and a second job hashes and writes. The project is not changed. The summary goes to the log.
class RetroChecksumCommands : public GenericData::SignalReceiver
{
public:
    static constexpr std::string_view WriteChecksumsId = "Retro.WriteMissingChecksums";
    static constexpr std::string_view SourceClassName = "RetroFilesSource";

    // Registers the command and the project tree's context entry.
    RetroChecksumCommands(GenericData::GDEEditorApplication& editor, RetroServiceCommands& services);
    ~RetroChecksumCommands() override;
    RetroChecksumCommands(const RetroChecksumCommands&) = delete;
    RetroChecksumCommands& operator=(const RetroChecksumCommands&) = delete;

    void WriteChecksums();
    // One source is selected and nothing else runs or asks.
    bool CanWriteChecksums() const;

    // The open preview, and the open message (a refusal, or nothing to fill); null when none.
    RetroChecksumPreviewDialog* Preview() const { return m_preview; }
    GenericData::GDEMessageDialog* Message() const { return m_message; }
    // The text of the last message shown.
    const std::string& MessageText() const { return m_messageText; }

private:
    RetroFilesSource* SelectedSource() const;
    void OnJobEnded(RetroRunnerJob& job, bool cancelled);
    void ShowPlan(const std::shared_ptr<const ChecksumPlan>& plan);
    void ShowMessage(const std::string& text);
    void OnPreviewClosed(GenericData::GDEDialogResult result);
    void OnMessageClosed(GenericData::GDEDialogResult result);

    GenericData::GDEEditorApplication& m_editor;
    RetroServiceCommands& m_services;
    RetroChecksumPreviewDialog* m_preview = nullptr;
    GenericData::GDEMessageDialog* m_message = nullptr;
    std::string m_messageText;
    GenericData::Connection m_previewClosed;
    GenericData::Connection m_messageClosed;
};

} // namespace RetroManager
