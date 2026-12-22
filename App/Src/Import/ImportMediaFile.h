#pragma once

#include <string>

namespace RetroManager
{

// A media file a source supplies for a game: the tag it is published under (lower case) and its path relative to the system folder as
// the source records it (the old ResolvedMedia).
struct ImportMediaFile
{
    std::string tag;
    std::string path;
};

} // namespace RetroManager
