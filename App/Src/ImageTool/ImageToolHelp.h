#pragma once

#include <string_view>

namespace RetroManager
{

// The usage text of RetroImageTool and its version.
class ImageToolHelp
{
public:
    ImageToolHelp() = delete;

    static constexpr std::string_view Version = "1.0.0";

    // The complete usage text, with an example for each command (made-up paths).
    [[nodiscard]] static std::string_view Text();
};

} // namespace RetroManager
