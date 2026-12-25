#pragma once

#include <string>

#include "Identify/IdentifySnapshot.h"

namespace RetroManager
{

// What a game is looked up and compared by, made from its snapshot values (on a worker: it normalises and allocates).
struct IdentifyGameKeys
{
    // The hashes as the DAT readers give them: lower-case hex of full width; empty when the game has none, or not a usable one.
    std::string crc32;
    std::string md5;
    std::string sha1;
    // The name the scanner gives the ROM file (the file name without its extension); empty when the game has no ROM path.
    std::string defaultName;
    // The same in lower case: what an arcade set is looked up by.
    std::string setName;

    [[nodiscard]] bool HasHashes() const { return !crc32.empty() || !md5.empty() || !sha1.empty(); }
    [[nodiscard]] static IdentifyGameKeys Of(const IdentifyGameInfo& game);
};

} // namespace RetroManager
