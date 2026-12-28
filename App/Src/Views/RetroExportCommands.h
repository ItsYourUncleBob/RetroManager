#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Export/ExportMode.h"
#include "Export/ExportPlanReport.h"
#include "Export/ExportRunPlan.h"
#include "Export/ExportRunResult.h"
#include "Signals.h"
#include "UniqueId.h"
#include "Views/RetroDestinationListModel.h"

namespace GenericData
{
class GDEEditorApplication;
class GDEMenuModel;
class GDEMessageDialog;
class GDEDialog;
enum class GDEDialogResult;
} // namespace GenericData

namespace RetroManager
{

class Destination;
class RetroDestinationPickerDialog;
class RetroExportPlanDialog;
class RetroServiceCommands;

// Export Data, Export New Data, Export Metadata Only and Export Gamelists (the four modes of ExportRunPlan): the "Export" submenu of the
// Collection menu and the context menu of a Destination. They act on the selected Destination; with none selected, on the only one the
// project has; with several, a picker dialog asks. They are disabled while a job runs, without a project and without a Destination. No
// default chords.
//
// The flow of one command (each step under its own dialog; nothing is written before the plan dialog's Export button is pressed):
//   1. the destination is checked (ExportDestinationCheck): a problem is shown in a message dialog and nothing else happens;
//   2. the plan is made under the modal progress dialog (ExportPlanJob; Cancel stops it): "Reading the project..." while the snapshot of the
//      project is taken on the main thread, then the sources and the destination are read on a worker;
//   3. the plan dialog (RetroExportPlanDialog) shows what would be added, replaced, removed and kept, the problems and the free space;
//   4. Export runs the same plan object under the progress dialog (ExportRunJob; Cancel at file level);
//   5. the summary and every failure and problem go to the Output panel, the status bar shows the summary, and Destination.LastExport is
//      set through the command stack (one undo step; the export itself is not an undo step: it is files on disk), also after a failed or
//      cancelled export.
class RetroExportCommands : public GenericData::SignalReceiver
{
public:
    static constexpr std::string_view ExportDataId = "Retro.ExportData";
    static constexpr std::string_view ExportNewDataId = "Retro.ExportNewData";
    static constexpr std::string_view ExportMetadataOnlyId = "Retro.ExportMetadataOnly";
    static constexpr std::string_view ExportGamelistsId = "Retro.ExportGamelists";
    static constexpr std::string_view DestinationClassName = "Destination";
    static constexpr std::string_view MenuTitle = "E&xport";
    // The most lines of problems written to the Output panel per export; the rest is counted.
    static constexpr std::size_t MaxLoggedProblems = 200;
    // The most deleted files named in the Output panel per export; the rest is counted.
    static constexpr std::size_t MaxLoggedRemovals = 200;

    // Registers the commands and the project tree's context entries.
    RetroExportCommands(GenericData::GDEEditorApplication& editor, RetroServiceCommands& services);
    ~RetroExportCommands() override;
    RetroExportCommands(const RetroExportCommands&) = delete;
    RetroExportCommands& operator=(const RetroExportCommands&) = delete;

    // The "Export" submenu, added to the Collection menu.
    void BuildMenu(GenericData::GDEMenuModel& model) const;

    // Starts the command (nothing when CanRun is false).
    void Run(ExportMode mode);
    [[nodiscard]] bool CanRun(ExportMode mode) const;
    void ExportData() { Run(ExportMode::Everything); }
    void ExportNewData() { Run(ExportMode::ChangesOnly); }
    void ExportMetadataOnly() { Run(ExportMode::MetadataOnly); }
    void ExportGamelists() { Run(ExportMode::GamelistsOnly); }
    bool CanExportData() const { return CanRun(ExportMode::Everything); }
    bool CanExportNewData() const { return CanRun(ExportMode::ChangesOnly); }
    bool CanExportMetadataOnly() const { return CanRun(ExportMode::MetadataOnly); }
    bool CanExportGamelists() const { return CanRun(ExportMode::GamelistsOnly); }

    // True from the start of a command until its flow has ended (a dialog is open or a job runs).
    [[nodiscard]] bool IsBusy() const { return m_stage != Stage::Idle; }
    // The open dialogs of the flow (null when none).
    RetroDestinationPickerDialog* PickerDialog() const { return m_picker; }
    RetroExportPlanDialog* PlanDialog() const { return m_planDialog; }
    GenericData::GDEMessageDialog* MessageDialog() const { return m_message; }
    // The result of the last export that ran (also one that was cancelled or failed).
    const ExportRunResult& LastResult() const { return m_lastResult; }
    // The most removals, replacements, files in the way and problems the plan dialog lists (ExportPlanReport::DefaultChangeLimit unless set; tests set it).
    void SetChangeLimit(std::size_t limit) { m_changeLimit = limit; }
    // How many exports have run to their end (tests wait for it).
    [[nodiscard]] std::size_t RunCount() const { return m_runCount; }

private:
    enum class Stage
    {
        Idle,
        Picking,
        Message,
        Planning,
        Reviewing,
        Running
    };

    void Register(GenericData::GDEEditorApplication& editor, std::string_view id, const char* label, const char* description, void (RetroExportCommands::*run)(),
                  bool (RetroExportCommands::*can)() const);
    // The destinations of the project in tree order.
    [[nodiscard]] std::vector<Destination*> AllDestinations() const;
    // The selected Destination, or null.
    [[nodiscard]] Destination* SelectedDestination() const;
    void Begin(const GenericData::UniqueId& destination);
    void Fail(const std::string& text);
    void OnMessageClosed(GenericData::GDEDialogResult result);
    void OnPickerClosed(GenericData::GDEDialogResult result);
    void OnPlanFinished(const std::shared_ptr<const ExportRunPlan>& plan, const std::string& error);
    void LogPlanDetails(const ExportRunPlan& plan, const ExportPlanReport& report) const;
    void OnPlanDialogClosed(GenericData::GDEDialogResult result);
    void OnRunFinished(const ExportRunResult& result);
    void Report(const ExportRunResult& result);
    void RecordLastExport(const ExportRunResult& result);
    [[nodiscard]] std::string CommandText(const char* suffix = nullptr) const;

    GenericData::GDEEditorApplication& m_editor;
    RetroServiceCommands& m_services;
    Stage m_stage = Stage::Idle;
    ExportMode m_mode = ExportMode::Everything;
    GenericData::UniqueId m_destination;
    std::string m_destinationName;
    std::shared_ptr<const ExportRunPlan> m_plan;
    ExportRunResult m_lastResult;
    std::size_t m_runCount = 0;
    std::size_t m_changeLimit = ExportPlanReport::DefaultChangeLimit;
    RetroDestinationPickerDialog* m_picker = nullptr;
    RetroExportPlanDialog* m_planDialog = nullptr;
    GenericData::GDEMessageDialog* m_message = nullptr;
    GenericData::Connection m_pickerClosed;
    GenericData::Connection m_planClosed;
    GenericData::Connection m_messageClosed;
};

} // namespace RetroManager
