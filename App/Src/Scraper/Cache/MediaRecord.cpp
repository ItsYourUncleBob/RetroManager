#include "Scraper/Cache/MediaRecord.h"

#include <algorithm>

namespace RetroManager
{

bool MediaRecord::IsPreferredFor(std::int32_t type) const
{
    return std::find(preferredForTypes.begin(), preferredForTypes.end(), type) != preferredForTypes.end();
}

bool MediaRecord::IsPreferredForSystem(std::int32_t type) const
{
    return std::find(preferredForSystemTypes.begin(), preferredForSystemTypes.end(), type) != preferredForSystemTypes.end();
}

} // namespace RetroManager
