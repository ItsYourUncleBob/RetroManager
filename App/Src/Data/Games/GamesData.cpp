#include "Data/Games/GamesData.h"

#include <string>

#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "Data/Games/RetroTreeColumns.h"

namespace RetroManager
{

GamesData::GamesData() = default;
GamesData::~GamesData() = default;

std::int32_t GamesData::CountIncludedGames() const
{
    std::int32_t total = 0;
    for (const std::unique_ptr<GDItem>& child : Children())
    {
        if (dynamic_cast<const RetroSystems*>(child.get()) == nullptr)
            continue;
        for (const std::unique_ptr<GDItem>& system : child->Children())
        {
            const RetroSystem& retroSystem = static_cast<const RetroSystem&>(*system);
            if (retroSystem.IsEffectivelyIncluded())
                total += retroSystem.CountIncludedGames();
        }
    }
    return total;
}

::GenericData::GDTreeCell GamesData::TreeCell(std::string_view columnId) const
{
    ::GenericData::GDTreeCell cell;
    if (columnId == RetroTreeColumns::Games)
        cell.text = std::to_string(m_includedGames.Total(*this));
    return cell;
}

void GamesData::OnCreated()
{
    SetName("Games");
}

} // namespace RetroManager
