#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace RetroManager
{

// Reads the file names out of the playlist files that group the files of one game.
class PlaylistParser
{
public:
    PlaylistParser() = delete;

    // An .m3u: one path per line, relative to the playlist's folder; empty lines and '#' lines are skipped. Backslashes become '/'.
    [[nodiscard]] static std::vector<std::string> ParseM3u(std::string_view text);
    // A .cue: the names of its FILE lines (quoted or not), as written.
    [[nodiscard]] static std::vector<std::string> ParseCue(std::string_view text);
};

} // namespace RetroManager
