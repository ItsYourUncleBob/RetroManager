#pragma once

#include <string>
#include <vector>

namespace RetroManager
{

// What the export needs to know of one MAME machine (names are lower case).
struct MameMachine
{
    // The parent or BIOS set this machine's ROMs come from; empty when none.
    std::string romof;
    // The devices it uses that have ROMs of their own (the others have nothing to copy).
    std::vector<std::string> devices;
    bool isBios = false;
    bool isDevice = false;
    // False for runnable="no" (devices and the like).
    bool isRunnable = true;
    // It has a <disk> that is not a nodump (a CHD).
    bool hasDisk = false;
    // It has a <rom> that is not a nodump.
    bool hasRom = false;
};

} // namespace RetroManager
