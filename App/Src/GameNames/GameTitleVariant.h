#pragma once

#include <string>
#include <vector>

namespace RetroManager
{

// One alternate of a game title, split into a main title and a subtitle and reduced to what the matcher compares.
struct GameTitleVariant
{
    // The tokens before the subtitle separator and after it (the subtitle may be empty).
    std::vector<std::string> mainTokens;
    std::vector<std::string> subTokens;
    // mainTokens followed by subTokens.
    std::vector<std::string> allTokens;
    // Sorted digit-only tokens of allTokens (the numbers of a title are part of its identity).
    std::vector<std::string> numberSig;
    // Sorted, unique, non-noise tokens of allTokens and of mainTokens.
    std::vector<std::string> identitySig;
    std::vector<std::string> mainIdentitySig;
    // Sorted, unique sequel-marker tokens of allTokens.
    std::vector<std::string> sequelMarkers;
};

} // namespace RetroManager
