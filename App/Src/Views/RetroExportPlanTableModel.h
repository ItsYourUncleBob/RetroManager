#pragma once

#include <cstddef>
#include <vector>

#include "Export/ExportPlanReport.h"
#include "Models/GDETableModel.h"

namespace RetroManager
{

// The rows of the plan dialog's table: Action, Kind, System, Game, Path, Size and Detail, over the rows of an ExportPlanReport (which the
// owner keeps alive longer than the model). Clicking a column header sorts the rows (stable; the size sorts as a number). Read-only.
class RetroExportPlanTableModel : public GenericData::GDETableModel
{
public:
    static constexpr int ActionColumn = 0;
    static constexpr int KindColumn = 1;
    static constexpr int SystemColumn = 2;
    static constexpr int GameColumn = 3;
    static constexpr int PathColumn = 4;
    static constexpr int SizeColumn = 5;
    static constexpr int DetailColumn = 6;

    explicit RetroExportPlanTableModel(const ExportPlanReport& report);

    // The report's row shown in `row`.
    [[nodiscard]] const ExportPlanRow& RowAt(int row) const { return m_report.rows[m_order[static_cast<std::size_t>(row)]]; }

    int RowCount() const override { return static_cast<int>(m_order.size()); }
    int ColumnCount() const override { return 7; }
    GenericData::GDETableColumn Column(int column) const override;
    std::string CellText(int row, int column) const override;
    std::string CellColorToken(int row, int column) const override;
    void RequestSort(int column, bool ascending) override;

private:
    const ExportPlanReport& m_report;
    // Indexes in the report's rows, in the order shown.
    std::vector<std::size_t> m_order;
};

} // namespace RetroManager
