#pragma once

#include <string>
#include <string_view>

#include "Imaging/MixGenerateTypes.h"
#include "Signals.h"
#include "UniqueId.h"

namespace GenericData
{
class GDDocument;
class GDEEditorApplication;
class GDEMenuModel;
class GDEMessageDialog;
enum class GDEDialogResult;
} // namespace GenericData

namespace RetroManager
{

class MixGenerateJob;
class RetroRunnerJob;
class RetroScrapeCommands;
class RetroServiceCommands;

// The mix commands: the "Mix" submenu of the Collection menu and the context entry of the Mixes node.
//
//   Regenerate Stale Mix Images   the pictures of the mix outputs whose picture is missing or was made from something that has changed
//   Regenerate All Mix Images     every picture of every output
//   Add Marquee Mix               the marquee mix of the old tool as a starting point (MarqueeMixTemplate), one undo step
//
// The scope of a regeneration is the selection: the selected games, else the selected systems, else the whole project.
// The run is a job under the modal progress dialog (cancel keeps the pictures made so far); it writes only under
// "<project folder>/Generated", never changes the project (no undo step, the document does not become dirty) and ends with the report in the Output panel
// and a one line summary in the status bar. A project that was never saved has no such folder: the command says so and does nothing. While a run goes on
// the scrape commands are disabled (it holds the scrape cache the same way an outside run does, BeginExternalRun) and, when it ends, the views that show
// generated pictures are told (RetroScrapeCommands::CacheChanged).
class RetroMixCommands : public GenericData::SignalReceiver
{
public:
    static constexpr std::string_view RegenerateStaleId = "Retro.RegenerateStaleMixImages";
    static constexpr std::string_view RegenerateAllId = "Retro.RegenerateAllMixImages";
    static constexpr std::string_view AddMarqueeMixId = "Retro.AddMarqueeMix";
    static constexpr std::string_view MenuTitle = "&Mix";
    static constexpr std::string_view MixesClassName = "MixData";
    static constexpr float ProgressDialogWidth = 640.0f;

    RetroMixCommands(GenericData::GDEEditorApplication& editor, RetroServiceCommands& services, RetroScrapeCommands& scrape);
    ~RetroMixCommands() override;
    RetroMixCommands(const RetroMixCommands&) = delete;
    RetroMixCommands& operator=(const RetroMixCommands&) = delete;

    void BuildMenu(GenericData::GDEMenuModel& model) const;

    void RegenerateStale();
    void RegenerateAll();
    // The picture of ONE output of ONE game (the Media tab's "Regenerate"), mode All. False when it cannot start (a job runs, no project, ...).
    bool RegenerateOutput(const GenericData::UniqueId& gameId, const GenericData::UniqueId& mixConfigId);
    void AddMarqueeMix();

    [[nodiscard]] bool CanRegenerate() const;
    [[nodiscard]] bool CanAddMarqueeMix() const;

    // The report of the last run, the text last written to the Output panel, the status bar text, and how many commands ran to their end.
    [[nodiscard]] const MixGenerateReport& LastReport() const { return m_lastReport; }
    [[nodiscard]] const std::string& LastLogText() const { return m_lastLog; }
    [[nodiscard]] const std::string& LastStatus() const { return m_lastStatus; }
    [[nodiscard]] std::size_t RunCount() const { return m_runCount; }
    [[nodiscard]] GenericData::GDEMessageDialog* MessageDialog() const { return m_message; }
    [[nodiscard]] bool IsRunning() const { return m_job != nullptr; }

private:
    void Register(GenericData::GDEEditorApplication& editor, std::string_view id, const char* label, const char* description, void (RetroMixCommands::*run)(),
                  bool (RetroMixCommands::*can)() const);
    void Begin(MixGenerateScope scope, MixGenerateMode mode, std::string command, const GenericData::UniqueId& onlyConfig);
    [[nodiscard]] MixGenerateScope ScopeOfSelection(std::string& what) const;
    void OnJobEnded(RetroRunnerJob& job, bool cancelled);
    void OnJobAbandoned(RetroRunnerJob& job);
    void Fail(const std::string& command, const std::string& text);
    void OnMessageClosed(GenericData::GDEDialogResult result);
    void Report(const std::string& text, const std::string& status);

    GenericData::GDEEditorApplication& m_editor;
    RetroServiceCommands& m_services;
    RetroScrapeCommands& m_scrape;
    MixGenerateJob* m_job = nullptr;
    GenericData::GDDocument* m_document = nullptr;
    std::string m_command;
    MixGenerateReport m_lastReport;
    std::string m_lastLog;
    std::string m_lastStatus;
    std::size_t m_runCount = 0;
    GenericData::GDEMessageDialog* m_message = nullptr;
    GenericData::Connection m_messageClosed;
};

} // namespace RetroManager
