#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Models/GDEListModel.h"
#include "Systems/RetroSystemInfo.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// The rows of the system picker's list: the systems of a table sorted by display name, each shown as "Display Name (id)", narrowed
// by a search text. The table must outlive the model.
class RetroSystemListModel : public GenericData::GDEListModel
{
public:
    explicit RetroSystemListModel(const RetroSystemTable& table);

    // Shows only the systems that match the text (RetroSystemLabels::Matches); empty shows all. Resets the rows.
    void SetFilter(std::string_view searchText);
    // The system of a row, or null for a row out of range.
    const RetroSystemInfo* InfoAt(int row) const;
    // The row of a system id in the shown rows, -1 when it is not shown.
    int RowOfId(std::string_view id) const;

    int RowCount() const override { return static_cast<int>(m_shown.size()); }
    std::string RowText(int row) const override;

private:
    std::vector<const RetroSystemInfo*> m_all;
    std::vector<const RetroSystemInfo*> m_shown;
};

} // namespace RetroManager
