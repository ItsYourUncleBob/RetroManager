#include "Views/RetroDestinationListModel.h"

#include <format>

namespace RetroManager
{

const RetroDestinationRow* RetroDestinationListModel::RowAt(int row) const
{
    return row >= 0 && row < RowCount() ? &m_rows[static_cast<std::size_t>(row)] : nullptr;
}

std::string RetroDestinationListModel::RowText(int row) const
{
    const RetroDestinationRow* item = RowAt(row);
    if (item == nullptr)
        return {};
    return item->root.empty() ? item->name : std::format("{}  ({})", item->name, item->root);
}

} // namespace RetroManager
