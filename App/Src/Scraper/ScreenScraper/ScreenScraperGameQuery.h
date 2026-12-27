#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

// What is known about a game when it is looked up with jeuInfos.php. Empty text and 0 mean unknown.
struct ScreenScraperGameQuery
{
    // ScreenScraper's id of the system (a number as text).
    std::string systemId;
    // ScreenScraper's game id (jeuid). When set the game is looked up by it alone: the server ignores everything else then, so nothing else is sent.
    std::string gameId;
    std::string md5;
    std::string crc32;
    std::string sha1;
    // The ROM's file name with extension, no folder. Always sent with the hashes: ScreenScraper matches by checksum first and then by
    // name in the same request, and the hash of a CHD container is often not in its database.
    std::string romName;
    // Bytes, 0 when unknown.
    std::uint64_t romSize = 0;
};

} // namespace RetroManager
