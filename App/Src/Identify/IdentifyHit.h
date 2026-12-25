#pragma once

#include <cstddef>
#include <string>

namespace RetroManager
{

// An entry of a DAT file that matches something a game in scope can be found by.
struct IdentifyHit
{
    // In the order of strength: a SHA-1 match beats MD5 beats CRC-32 (a weak match, see IdentifyPlanner); a set name is the arcade match.
    enum class Kind
    {
        Sha1,
        Md5,
        Crc32,
        SetName
    };

    Kind kind = Kind::Sha1;
    // What matched: the hash, or the lower-case set name.
    std::string key;
    // The entry: its name, its description, and the name of the ROM inside it that matched (empty for a set name).
    std::string entryName;
    std::string description;
    std::string romName;
    // The name of the DAT (its header, else the file's name).
    std::string datName;
    // 0 for the user's DAT files, 1 for the libretro database.
    int group = 0;
    // The place of the file in the order the files win in (the user's files first, each group by path).
    std::size_t fileIndex = 0;
};

} // namespace RetroManager
