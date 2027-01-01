#pragma once

#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Error.h"
#include "GameLists/GameListNewEntry.h"

namespace RetroManager
{

// Adds <game> elements before </gameList> in the bytes of a gamelist.xml, in the list's own line ends and indentation. Every other
// byte stays. Pure: bytes and values in, bytes out. What is accepted is what GameListMarkup accepts.
class GameListEntryAppender
{
public:
    GameListEntryAppender() = delete;

    // The new bytes. The result is read again: it must hold the old entries and then the new ones, and differ from `bytes` only by
    // what was put in (a list written as "<gameList />" gets an end tag).
    [[nodiscard]] static std::expected<std::string, GenericData::Error> Append(std::string_view bytes, std::span<const GameListNewEntry> entries);

    // A whole list with the entries, for a system that has none.
    [[nodiscard]] static std::string NewList(std::span<const GameListNewEntry> entries);

    // The entries whose path no <game> or <folder> of the list names (compared without "./" and without regard to ASCII case), each
    // path once. `bytes` empty: there is no list.
    [[nodiscard]] static std::expected<std::vector<GameListNewEntry>, GenericData::Error> NotListed(std::string_view bytes,
                                                                                                    std::span<const GameListNewEntry> entries);
};

} // namespace RetroManager
