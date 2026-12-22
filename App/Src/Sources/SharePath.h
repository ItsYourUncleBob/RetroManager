#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace RetroManager
{

// Share paths: POSIX style, UTF-8, rooted at the root of the SHARE partition or the share folder ("/roms/snes/Game.sfc"; the root is
// "/"). The same text is used for an image and a folder. These work on the text only.
class SharePath
{
public:
    SharePath() = delete;

    // The path with "." and empty parts removed, ".." resolved (at the root it stays there), a leading "/" and no trailing one.
    [[nodiscard]] static std::string Clean(std::string_view path);
    // The parts of the cleaned path.
    [[nodiscard]] static std::vector<std::string> Split(std::string_view path);
    // Directory and name joined and cleaned; `name` may be a relative path with "..".
    [[nodiscard]] static std::string Join(std::string_view directory, std::string_view name);
    // "/roms/snes" for "/roms/snes/Game.sfc"; "/" for "/roms" and "/".
    [[nodiscard]] static std::string Parent(std::string_view path);
    // The last part, "" for the root.
    [[nodiscard]] static std::string FileName(std::string_view path);
};

} // namespace RetroManager
