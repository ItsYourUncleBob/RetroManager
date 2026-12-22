#pragma once

#include <string>
#include <vector>

#include "Sources/FileEntry.h"

namespace RetroManager
{

// One match of a search: the share path and what the tree knows of it.
struct BrowserSearchHit
{
    std::string path;
    FileEntry entry;
};

// All the matches (up to the limit), in tree order (folders first at each level), and how many there were in all.
struct BrowserSearchResult
{
    std::vector<BrowserSearchHit> hits;
    std::size_t totalMatches = 0;
};

} // namespace RetroManager
