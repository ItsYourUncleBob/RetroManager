#pragma once

#include <string>
#include <vector>

#include "Models/GDEListModel.h"
#include "UniqueId.h"

namespace RetroManager
{

// One destination of the project as the picker shows it.
struct RetroDestinationRow
{
    GenericData::UniqueId id;
    std::string name;
    std::string root;
};

// The rows of the destination picker: "Name  (folder)".
class RetroDestinationListModel : public GenericData::GDEListModel
{
public:
    explicit RetroDestinationListModel(std::vector<RetroDestinationRow> rows) : m_rows(std::move(rows)) {}

    const RetroDestinationRow* RowAt(int row) const;
    int RowCount() const override { return static_cast<int>(m_rows.size()); }
    std::string RowText(int row) const override;

private:
    std::vector<RetroDestinationRow> m_rows;
};

} // namespace RetroManager
