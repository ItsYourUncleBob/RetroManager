#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Import/Legacy/LegacyObject.h"
#include "Import/Legacy/LegacySystem.h"

namespace RetroManager
{

// What a `.batoceraproj` file holds, as plain values.
struct LegacyBatoceraProject
{
    std::string projectName;
    std::string pixelcadeMarqueesSourcePath;
    std::string targetRomsPath;
    // How many `BatoceraPlatform` objects the configuration held (they have no home in the new project).
    std::size_t platforms = 0;
    // The `BatoceraImageRef` and `BatoceraShareRef` objects of the `BatoceraConfig`, in file order, with their `MetaDataMapEntry` children.
    std::vector<LegacyObject> sources;
    std::vector<LegacySystem> systems;
};

} // namespace RetroManager
