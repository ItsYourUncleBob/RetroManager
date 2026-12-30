#include "GameLists/SourceGameListSnapshot.h"

namespace RetroManager
{

std::size_t SourceGameListSnapshot::SystemCount() const
{
    std::size_t count = 0;
    for (const SourceGameListSource& source : sources)
        count += source.systems.size();
    return count;
}

std::size_t SourceGameListSnapshot::GameCount() const
{
    std::size_t count = 0;
    for (const SourceGameListSource& source : sources)
    {
        for (const SourceGameListSystem& system : source.systems)
            count += system.games.size();
    }
    return count;
}

} // namespace RetroManager
