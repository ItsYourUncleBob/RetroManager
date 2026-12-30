#pragma once

#include <vector>

#include "Import/Legacy/LegacyContext.h"
#include "Import/Legacy/LegacyObject.h"

namespace RetroManager
{

// The scraper configuration (`RetroScraperConfig` and below) into the project's `ScraperConfig`. No instances.
class LegacyConfigConverter
{
public:
    LegacyConfigConverter() = delete;

    static void Convert(LegacyContext& context, const std::vector<LegacyObject>& configs);
};

} // namespace RetroManager
