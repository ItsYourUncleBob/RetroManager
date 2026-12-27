#include "Bios/MameDependencies.h"

#include <set>

#include "Systems/BiosHeadingMatch.h"

namespace RetroManager
{

void MameDependencies::Add(std::string name, MameMachine machine)
{
    m_machines[BiosHeadingMatch::Key(name)] = std::move(machine);
}

const MameMachine* MameDependencies::Find(std::string_view name) const
{
    const auto found = m_machines.find(BiosHeadingMatch::Key(name));
    return found == m_machines.end() ? nullptr : &found->second;
}

std::vector<std::string> MameDependencies::Closure(std::string_view machine, bool includeDevices) const
{
    const std::string root = BiosHeadingMatch::Key(machine);
    std::vector<std::string> result;
    std::set<std::string> seen;
    seen.insert(root);
    std::vector<std::string> pending;
    pending.push_back(root);
    while (!pending.empty())
    {
        const std::string current = std::move(pending.back());
        pending.pop_back();
        const MameMachine* known = Find(current);
        if (known == nullptr)
            continue;
        std::vector<std::string> next;
        if (!known->romof.empty())
            next.push_back(known->romof);
        if (includeDevices)
            next.insert(next.end(), known->devices.begin(), known->devices.end());
        for (const std::string& name : next)
        {
            if (!seen.insert(name).second)
                continue;
            result.push_back(name);
            pending.push_back(name);
        }
    }
    return result;
}

bool MameDependencies::BiosHasDisk(std::string_view set) const
{
    const MameMachine* known = Find(set);
    return known != nullptr && known->isBios && known->hasDisk;
}

} // namespace RetroManager
