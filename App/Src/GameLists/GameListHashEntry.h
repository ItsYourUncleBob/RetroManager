#pragma once

#include <string>

namespace RetroManager
{

// One <game> of a gamelist.xml as GameListHashEditor sees it.
struct GameListHashEntry
{
    // The text of <path>, entities decoded.
    std::string romPath;
    // True when the element is absent or empty.
    bool needsCrc32 = false;
    bool needsMd5 = false;
};

} // namespace RetroManager
