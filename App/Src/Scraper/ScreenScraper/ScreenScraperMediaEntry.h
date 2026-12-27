#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

// One entry of a medias[] array of a game or system answer. The entry's own URL is deliberately not kept: ScreenScraper puts the
// developer and user credentials into it. The download URL is built when it is used (ScreenScraperClient::BuildGameMediaUrl).
struct ScreenScraperMediaEntry
{
    // "box-2D", "wheel", "ss" ...
    std::string type;
    // "jeu", "systeme", "bios" ...: filter to "jeu" for game art.
    std::string parent;
    // "wor", "us", "eu", "jp", "ss" ... or empty.
    std::string region;
    // The disc or support number ("1", "2" ...) of the multi-support types (support-2D, support-3D, support-texture); empty
    // for the others. mediaJeu.php needs it as "[n]" after the selector, or it answers NOMEDIA for every region of a multi-disc game.
    std::string support;
    std::string crc;
    std::string md5;
    std::string sha1;
    std::uint64_t size = 0;
    // The file extension ("png", "jpg", "mp4"): authoritative, do not guess it from a URL.
    std::string format;
};

} // namespace RetroManager
