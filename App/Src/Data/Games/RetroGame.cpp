#include "Data/Games/RetroGame.h"

#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroTreeColumns.h"

namespace RetroManager
{

RetroGame::RetroGame() = default;
RetroGame::~RetroGame() = default;

bool RetroGame::IsEffectivelyIncluded() const
{
    if (!IsIncluded())
        return false;
    const RetroSystem* system = dynamic_cast<const RetroSystem*>(Owner());
    return system == nullptr || system->IsEffectivelyIncluded();
}

::GenericData::GDTreeCell RetroGame::ExcludedCell()
{
    ::GenericData::GDTreeCell cell;
    cell.icon = "close";
    cell.colorToken = "@Error";
    return cell;
}

::GenericData::GDTreeCell RetroGame::TreeCell(std::string_view columnId) const
{
    if (columnId == RetroTreeColumns::Included && !IsEffectivelyIncluded())
        return ExcludedCell();
    return ::GenericData::GDTreeCell();
}

bool RetroGame::IsDimmedInTree() const
{
    return !IsEffectivelyIncluded();
}

bool RetroGame::IsActiveInTree() const
{
    return IsEffectivelyIncluded();
}

} // namespace RetroManager
