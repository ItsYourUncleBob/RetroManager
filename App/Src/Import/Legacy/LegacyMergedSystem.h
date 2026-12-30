#pragma once

#include <string>
#include <vector>

#include "Import/Legacy/LegacyGame.h"
#include "Systems/RetroSystemInfo.h"

namespace RetroManager
{

// The old system objects of one system id (normally one) with their games in file order, ready to become one `RetroSystem`.
struct LegacyMergedSystem
{
    // The system-table entry; never null.
    const RetroSystemInfo* info = nullptr;
    bool isIncluded = false;
    int maxGamesToKeep = 0;
    // How many old objects were merged.
    std::size_t objects = 0;
    std::vector<LegacyGame*> games;
};

} // namespace RetroManager
