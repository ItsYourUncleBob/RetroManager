#pragma once

#include <string>
#include <vector>

#include "Models/GDETableModel.h"

namespace RetroManager
{

// A read-only table of text: the columns given and the rows added (each as many texts as there are columns). What the result dialogs show.
class RetroTextTableModel : public GenericData::GDETableModel
{
public:
    explicit RetroTextTableModel(std::vector<GenericData::GDETableColumn> columns) : m_columns(std::move(columns)) {}

    // Appends a row; the texts beyond the columns are ignored and missing ones are empty.
    void AddRow(std::vector<std::string> cells);

    int RowCount() const override { return static_cast<int>(m_rows.size()); }
    int ColumnCount() const override { return static_cast<int>(m_columns.size()); }
    GenericData::GDETableColumn Column(int column) const override { return m_columns[static_cast<std::size_t>(column)]; }
    std::string CellText(int row, int column) const override;

private:
    std::vector<GenericData::GDETableColumn> m_columns;
    std::vector<std::vector<std::string>> m_rows;
};

} // namespace RetroManager
