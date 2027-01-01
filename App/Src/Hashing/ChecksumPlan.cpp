#include "Hashing/ChecksumPlan.h"

namespace RetroManager
{

std::size_t ChecksumPlan::ToFill() const
{
    std::size_t count = 0;
    for (const ChecksumSystem& system : systems)
        count += system.wanted.size();
    return count;
}

std::size_t ChecksumPlan::ListsToWrite() const
{
    std::size_t count = 0;
    for (const ChecksumSystem& system : systems)
        count += system.wanted.empty() ? 0 : 1;
    return count;
}

std::map<std::string, std::size_t> ChecksumPlan::LeftOut() const
{
    std::map<std::string, std::size_t> total;
    for (const ChecksumSystem& system : systems)
    {
        for (const auto& [reason, count] : system.leftOut)
            total[reason] += count;
    }
    return total;
}

} // namespace RetroManager
