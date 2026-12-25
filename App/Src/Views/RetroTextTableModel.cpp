#include "Views/RetroTextTableModel.h"

namespace RetroManager
{

void RetroTextTableModel::AddRow(std::vector<std::string> cells)
{
    cells.resize(m_columns.size());
    m_rows.push_back(std::move(cells));
    RowsInserted.Emit(static_cast<int>(m_rows.size()) - 1, 1);
}

std::string RetroTextTableModel::CellText(int row, int column) const
{
    if (row < 0 || row >= RowCount() || column < 0 || column >= ColumnCount())
        return {};
    return m_rows[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)];
}

} // namespace RetroManager
