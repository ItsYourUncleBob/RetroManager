#pragma once

#include <string>

namespace RetroManager
{

// One row of a merge plan, as text: the file is edited by the user, so merge-apply checks every value it reads.
struct MergePlanRow
{
    std::string action;
    std::string system;
    // Share paths: "/roms/snes/Game.sfc" in the image, and in the collection.
    std::string source;
    std::string target;
    // The <name> of the game list entry.
    std::string name;
    // Bytes of every file of the game.
    std::string size;
    // "md5:<HEX>" of the content of the source file (a one-file zip: of the file in it), or empty.
    std::string hash;
    std::string reason;
    // The official title, or the file of the collection, that the row was matched with.
    std::string matched;
};

} // namespace RetroManager
