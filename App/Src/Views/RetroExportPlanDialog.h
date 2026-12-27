#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Dialogs/GDEDialog.h"
#include "Export/ExportPlanReport.h"
#include "Export/ExportRunPlan.h"
#include "Views/RetroExportPlanTableModel.h"

namespace GenericData
{
class GDEButton;
class GDELabel;
class GDETableView;
} // namespace GenericData

namespace RetroManager
{

// What an export is going to do, shown before anything is written: the destination and its folder, the mode, the files to add, replace,
// remove and keep (by ROMs, media and BIOS) with sizes, the game lists, the free space against the bytes to write, and a scrollable table
// of what will happen: one row per file removed, replaced or added, per game list written, per file in the way, problem and note (action,
// kind, system, game, path, size, detail; click a header to sort). More than a few additions are shown as totals per system, not one by
// one. Buttons: Export and Cancel; Cancel is the default (Return and Escape) when the plan removes files, has serious problems or does
// not fit; notes never do. A plan with nothing to do says so and offers only Close. Nothing is written by this dialog: the owner starts the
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
    // The table of rows and the model under it.
    GenericData::GDETableView* ItemsTable() const { return m_table; }
    const RetroExportPlanTableModel& ItemsModel() const { return *m_model; }
    // The line that says how many rows are not listed; null when every row is.
    GenericData::GDELabel* HiddenLabel() const { return m_hidden; }
    // The headline above the table ("Problems and files in the way (1)" or "No problems").
    GenericData::GDELabel* ProblemsLabel() const { return m_problems; }

private:
    std::shared_ptr<const ExportRunPlan> m_plan;
    ExportPlanReport m_report;
    std::unique_ptr<RetroExportPlanTableModel> m_model;
    GenericData::GDELabel* m_hidden = nullptr;
    GenericData::GDELabel* m_problems = nullptr;
    GenericData::GDETableView* m_table = nullptr;
    GenericData::GDEButton* m_export = nullptr;
    GenericData::GDEButton* m_cancel = nullptr;
    GenericData::GDEButton* m_close = nullptr;
};

} // namespace RetroManager
