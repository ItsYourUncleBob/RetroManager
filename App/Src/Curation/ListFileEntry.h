#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace RetroManager
{

// One line of a list file: a game of the list, with the other titles it is known by.
struct ListFileEntry
{
    // The line as written (trimmed).
    std::string text;
    // The titles the line names: the line split at ':' with the parts trimmed and the empty ones dropped. The first is the title.
    std::vector<std::string> aliases;
    // 1-based line number in the file.
    std::size_t line = 0;
};

} // namespace RetroManager
