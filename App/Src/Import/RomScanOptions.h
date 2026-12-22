#pragma once

namespace RetroManager
{

struct RomScanOptions
{
    // How many levels of folders below the system's folder are searched (0: only the folder itself). Multi-disc games sit one level
    // down; a few more are allowed for sorted collections.
    int maxDepth = 4;
    // False: a system folder with a gamelist.xml is not scanned (the result only says that the list is there).
    bool scanWhenGameListExists = true;
};

} // namespace RetroManager
