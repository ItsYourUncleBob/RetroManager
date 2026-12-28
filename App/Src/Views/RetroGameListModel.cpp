#include "Views/RetroGameListModel.h"

#include <algorithm>
#include <cctype>

namespace RetroManager
{

namespace
{

std::string Lower(std::string_view text)
{
    std::string lower(text);
    std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower;
}

} // namespace

void RetroGameListModel::SetGames(std::vector<MixPreviewGame> games)
{
    m_all = std::move(games);
    SetFilter(m_filter);
}

void RetroGameListModel::SetFilter(std::string_view searchText)
{
    m_filter = Lower(searchText);
    m_shown.clear();
    for (std::size_t i = 0; i < m_all.size(); ++i)
        if (m_filter.empty() || Lower(m_all[i].name).find(m_filter) != std::string::npos)
            m_shown.push_back(i);
    Reset.Emit();
}

const MixPreviewGame* RetroGameListModel::GameAt(int row) const
{
    if (row < 0 || row >= RowCount())
        return nullptr;
    return &m_all[m_shown[static_cast<std::size_t>(row)]];
}

int RetroGameListModel::RowOfGame(const GenericData::UniqueId& id) const
{
    for (std::size_t row = 0; row < m_shown.size(); ++row)
        if (m_all[m_shown[row]].gameId == id)
            return static_cast<int>(row);
    return -1;
}

std::string RetroGameListModel::RowText(int row) const
{
    const MixPreviewGame* game = GameAt(row);
    return game != nullptr ? game->name : std::string();
}

} // namespace RetroManager
