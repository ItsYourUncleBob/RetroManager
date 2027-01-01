#pragma once

#include <string>

namespace RetroManager
{

// One file that a playlist (.m3u, .cue, .gdi) names. Both paths are relative to the system's folder, with '/'.
struct RomPlaylistLink
{
    std::string member;
    std::string playlist;
};

} // namespace RetroManager
