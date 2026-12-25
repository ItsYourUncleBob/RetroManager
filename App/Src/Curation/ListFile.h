#pragma once

#include <cstddef>
#include <vector>

#include "Curation/ListFileEntry.h"

namespace RetroManager
{

// A list file as read: the entries in file order (the order is the ranking), and what was left out.
struct ListFile
{
    std::vector<ListFileEntry> entries;
    std::size_t commentLines = 0;
    std::size_t blankLines = 0;
    // Lines that only repeat an earlier entry (same titles, any case); the first one is kept.
    std::size_t duplicateLines = 0;
    // Lines with nothing but ':' and spaces.
    std::size_t emptyEntries = 0;
    // How the bytes were read: "UTF-8", "UTF-8 (with BOM)", "UTF-16", or "Windows-1252" when the bytes are not valid UTF-8.
    std::string encoding;
};

} // namespace RetroManager
