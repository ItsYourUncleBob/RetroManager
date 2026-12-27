#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Dialogs/GDEDialog.h"
#include "Export/ExportPlanReport.h"
#include "Export/ExportRunPlan.h"
#include "Views/RetroTextTableModel.h"

namespace GenericData
{
class GDEButton;
class GDELabel;
class GDETableView;
} // namespace GenericData

namespace RetroManager
{

// What an export is going to do, shown before anything is written: the destination and its folder, the mode, the files to add, replace,
// remove and keep (by ROMs, media and BIOS) with sizes, the game lists, the free space against the bytes to write, and a scrollable table of
// the problems and conflicts. Buttons: Export and Cancel; Cancel is the default (Return and Escape) when the plan removes files, has serious
// problems or does not fit. A plan with nothing to do says so and offers only Close. Nothing is written by this dialog: the owner starts the
// export when it closes with Ok. Asynchronous like every dialog of the library: add it with GDEApplication::AddWindow, connect to Closed and Open.
class RetroExportPlanDialog : public GenericData::GDEDialog
{
public:
    RetroExportPlanDialog(GenericData::GDEWindow& parent, std::shared_ptr<const ExportRunPlan> plan, ExportPlanReport report);
    ~RetroExportPlanDialog() override;

    const std::shared_ptr<const ExportRunPlan>& Plan() const { return m_plan; }
    const ExportPlanReport& Report() const { return m_report; }
    // The Export button; null when the plan has nothing to do.
    GenericData::GDEButton* ExportButton() const { return m_export; }
    // The Cancel button; null when the plan has nothing to do.
    GenericData::GDEButton* CancelButton() const { return m_cancel; }
    // The Close button of a plan with nothing to do, else null.
    GenericData::GDEButton* CloseButton() const { return m_close; }
    GenericData::GDETableView* ProblemsTable() const { return m_table; }
    const RetroTextTableModel& ProblemsModel() const { return *m_model; }

private:
    std::shared_ptr<const ExportRunPlan> m_plan;
    ExportPlanReport m_report;
    std::unique_ptr<RetroTextTableModel> m_model;
    GenericData::GDETableView* m_table = nullptr;
    GenericData::GDEButton* m_export = nullptr;
    GenericData::GDEButton* m_cancel = nullptr;
    GenericData::GDEButton* m_close = nullptr;
};

} // namespace RetroManager
