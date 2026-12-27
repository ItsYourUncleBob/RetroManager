#pragma once

#include <string>
#include <string_view>

#include "Systems/RetroSystemInfo.h"

namespace RetroManager
{

// How the headings of a Batocera share's bios/readme.txt ("Nintendo Gameboy Advance:") are matched with the systems of the table: without
// regard to case and to white space around the text.
class BiosHeadingMatch
{
public:
    BiosHeadingMatch() = delete;

    // The text trimmed and in ASCII lower case; empty when nothing is left.
    [[nodiscard]] static std::string Key(std::string_view text);
    // True when the key (made by Key) is one of the system's BiosListNames, or else its DisplayName or Id.
    [[nodiscard]] static bool Matches(const RetroSystemInfo& system, std::string_view key);
    // The same, over the BiosListNames only (what the system is called in the list, when it differs from ours).
    [[nodiscard]] static bool MatchesListName(const RetroSystemInfo& system, std::string_view key);
};

} // namespace RetroManager
