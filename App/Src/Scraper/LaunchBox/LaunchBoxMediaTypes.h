#pragma once

#include <string_view>
#include <vector>

#include "Data/RetroEnums.h"

namespace RetroManager
{

// How the kinds of game image of this program map to the <Type> texts of LaunchBox (ported from the old LaunchBoxTypesFor).
class LaunchBoxMediaTypes
{
public:
    LaunchBoxMediaTypes() = delete;

    // The LaunchBox types that count as this kind, preferred first (the reconstructed box scans come after the plain ones). Empty when
    // LaunchBox has nothing of this kind (the kinds only ScreenScraper knows, and every mix).
    [[nodiscard]] static std::vector<std::string_view> TypesFor(GameImageMediaType type);
};

} // namespace RetroManager
