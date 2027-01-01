#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace RetroManager
{

// One element of a gamelist.xml and where it is in the bytes (GameListMarkup).
struct GameListElement
{
    // Lower case.
    std::string name;
    std::size_t start = 0;   // the '<'
    std::size_t nameEnd = 0; // after the name of the start tag
    std::size_t tagEnd = 0;  // after the '>' of the start tag
    std::size_t contentEnd = 0; // the '<' of the end tag
    std::size_t end = 0;        // after the element
    // The end of the last thing inside that is not white space.
    std::size_t lastContentEnd = 0;
    bool selfClosing = false;
    bool blank = true;
    // Positions in the list of elements.
    std::vector<std::size_t> children;
};

} // namespace RetroManager
