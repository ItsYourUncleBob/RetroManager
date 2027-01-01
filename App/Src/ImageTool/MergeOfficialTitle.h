#pragma once

#include <cstddef>
#include <string>

namespace RetroManager
{

// One title of the official lists (MergeOfficialList).
struct MergeOfficialTitle
{
    std::string name;
    // The chosen title of the game when this is another version of it (the DAT's "cloneof"), else empty.
    std::string parent;
    // Its files: more than one for a disc with tracks.
    std::size_t files = 0;

    // The entry that stands for the game: the parent of a clone, else this one.
    const std::string& Game() const { return parent.empty() ? name : parent; }
};

} // namespace RetroManager
