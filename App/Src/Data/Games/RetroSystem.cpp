#include "Data/Games/RetroSystem.h"

#include <string>

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroTreeColumns.h"

namespace RetroManager
{

RetroSystem::RetroSystem() = default;
RetroSystem::~RetroSystem() = default;

std::int32_t RetroSystem::CountIncludedGames() const
{
    std::int32_t count = 0;
    // The class allows only RetroGame (or a class derived from it) as a child, and the library refuses anything else.
    for (const std::unique_ptr<GDItem>& child : Children())
        count += static_cast<const RetroGame&>(*child).IsIncluded() ? 1 : 0;
    return count;
}

::GenericData::GDTreeCell RetroSystem::TreeCell(std::string_view columnId) const
{
    ::GenericData::GDTreeCell cell;
    if (columnId == RetroTreeColumns::Included)
    {
        if (!IsEffectivelyIncluded())
            cell = RetroGame::ExcludedCell();
    }
    else if (columnId == RetroTreeColumns::Games)
    {
        if (IsEffectivelyIncluded())
            cell.text = std::to_string(CountIncludedGames());
    }
    return cell;
}

bool RetroSystem::IsDimmedInTree() const
{
    return !IsEffectivelyIncluded();
}

bool RetroSystem::IsActiveInTree() const
{
    return IsEffectivelyIncluded();
}

} // namespace RetroManager
