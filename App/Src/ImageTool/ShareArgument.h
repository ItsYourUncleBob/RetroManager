#pragma once

#include <string>
#include <string_view>

namespace RetroManager
{

// A path typed on the command line for something inside the image: "roms/snes/Game.sfc", "/roms/snes/Game.sfc" and
// "\roms\snes\Game.sfc" all mean the same share path.
class ShareArgument
{
public:
    ShareArgument() = delete;

    // The cleaned share path ("/roms/snes/Game.sfc").
    [[nodiscard]] static std::string Normalize(std::string_view argument);
};

} // namespace RetroManager
