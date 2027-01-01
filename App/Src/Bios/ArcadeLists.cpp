#include "Bios/ArcadeLists.h"

namespace RetroManager
{

bool ArcadeLists::UsesFbneo(std::string_view systemId)
{
    return systemId == "fbneo" || systemId == "neogeo";
}

const MameDependencies* ArcadeLists::First(std::string_view systemId) const
{
    return UsesFbneo(systemId) && fbneo != nullptr ? fbneo.get() : mame.get();
}

const MameDependencies* ArcadeLists::Second(std::string_view systemId) const
{
    return UsesFbneo(systemId) && fbneo != nullptr ? mame.get() : nullptr;
}

const MameMachine* ArcadeLists::Find(std::string_view systemId, std::string_view set) const
{
    const MameDependencies* first = First(systemId);
    return first != nullptr ? first->Find(set, Second(systemId)) : nullptr;
}

std::vector<std::string> ArcadeLists::Closure(std::string_view systemId, std::string_view set, bool includeDevices) const
{
    const MameDependencies* first = First(systemId);
    return first != nullptr ? first->Closure(set, includeDevices, Second(systemId)) : std::vector<std::string>();
}

bool ArcadeLists::BiosHasDisk(std::string_view systemId, std::string_view set) const
{
    const MameMachine* known = Find(systemId, set);
    return known != nullptr && known->isBios && known->hasDisk;
}

} // namespace RetroManager
