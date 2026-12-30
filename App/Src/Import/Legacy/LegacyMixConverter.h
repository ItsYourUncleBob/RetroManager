#pragma once

#include <vector>

#include "Import/Legacy/LegacyContext.h"
#include "Import/Legacy/LegacyObject.h"

namespace RetroManager
{

// The mixes (`MixData` and below) into the project's `MixData`: mix images and their fallbacks, layers with their transform and display components,
// image operations, shared and embedded media sources, static images. No instances.
class LegacyMixConverter
{
public:
    LegacyMixConverter() = delete;

    static void Convert(LegacyContext& context, const std::vector<LegacyObject>& mixes);
};

} // namespace RetroManager
