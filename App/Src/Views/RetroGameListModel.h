#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Imaging/MixPreviewGames.h"
#include "Models/GDEListModel.h"

namespace RetroManager
{

// The rows of the game picker's list: games by name, narrowed by a search text (case insensitive, a part of the name). Built for thousands of games: the
// list view paints the visible rows only, and the filter is one pass over the names.
class RetroGameListModel : public GenericData::GDEListModel
{
public:
    RetroGameListModel() = default;

    void SetGames(std::vector<MixPreviewGame> games);
    // Shows only the games whose name contains the text; empty shows all. Resets the rows.
    void SetFilter(std::string_view searchText);
    // The game of a row, or null for a row out of range.
    [[nodiscard]] const MixPreviewGame* GameAt(int row) const;
    // The row of a game in the shown rows, -1 when it is not shown.
    [[nodiscard]] int RowOfGame(const GenericData::UniqueId& id) const;
    [[nodiscard]] std::size_t TotalCount() const { return m_all.size(); }

    int RowCount() const override { return static_cast<int>(m_shown.size()); }
    std::string RowText(int row) const override;

private:
    std::vector<MixPreviewGame> m_all;
    std::vector<std::size_t> m_shown;
    std::string m_filter;
};

} // namespace RetroManager
