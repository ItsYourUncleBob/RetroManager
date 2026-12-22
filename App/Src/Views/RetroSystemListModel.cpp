#include "Views/RetroSystemListModel.h"

#include "Systems/RetroSystemLabels.h"

namespace RetroManager
{

RetroSystemListModel::RetroSystemListModel(const RetroSystemTable& table) : m_all(RetroSystemLabels::SortedByName(table)), m_shown(m_all)
{
}

void RetroSystemListModel::SetFilter(std::string_view searchText)
{
    m_shown.clear();
    for (const RetroSystemInfo* info : m_all)
    {
        if (RetroSystemLabels::Matches(*info, searchText))
            m_shown.push_back(info);
    }
    Reset.Emit();
}

const RetroSystemInfo* RetroSystemListModel::InfoAt(int row) const
{
    return row >= 0 && row < RowCount() ? m_shown[static_cast<std::size_t>(row)] : nullptr;
}

int RetroSystemListModel::RowOfId(std::string_view id) const
{
    for (std::size_t i = 0; i < m_shown.size(); ++i)
    {
        if (m_shown[i]->id == id)
            return static_cast<int>(i);
    }
    return -1;
}

std::string RetroSystemListModel::RowText(int row) const
{
    const RetroSystemInfo* info = InfoAt(row);
    return info != nullptr ? RetroSystemLabels::Label(*info) : std::string();
}

} // namespace RetroManager
