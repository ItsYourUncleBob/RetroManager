#include "Scraper/Scrape/ScrapeSnapshot.h"

namespace RetroManager
{

std::size_t ScrapeSnapshot::SlotCount() const
{
    std::size_t count = 0;
    for (const ScrapeSystemWork& system : systems)
    {
        count += system.systemSlots.size();
        for (const ScrapeGameWork& game : system.games)
            count += game.slots.size();
    }
    return count;
}

std::size_t ScrapeSnapshot::GameCount() const
{
    std::size_t count = 0;
    for (const ScrapeSystemWork& system : systems)
        count += system.games.size();
    return count;
}

} // namespace RetroManager
