#pragma once

#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Error.h"
#include "GameLists/GameListHashEntry.h"
#include "GameLists/GameListHashFill.h"

namespace RetroManager
{

// Fills empty <crc32> and <md5> elements in the bytes of a gamelist.xml. Every other byte stays. Pure: bytes and values in, bytes out.
//
// Only UTF-8 text (a byte order mark is kept) that is well-formed and has a <gameList> root is accepted; a document type declaration is
// not. An element is empty when it is self-closing or holds only white space; only a field with no filled element is written. An empty
// element gets the value; an absent one is added after the last child of the entry, on its own line with that child's indentation (on
// the same line when that child shares its line).
class GameListHashEditor
{
public:
    GameListHashEditor() = delete;

    // One entry per <game> element, in file order.
    [[nodiscard]] static std::expected<std::vector<GameListHashEntry>, GenericData::Error> Read(std::string_view bytes);

    // The new bytes. A value for a field that is not empty, a value that is not upper-case hex of the right length and an entry that is
    // not there are Errors. The result is checked with Check before it is returned.
    [[nodiscard]] static std::expected<std::string, GenericData::Error> Fill(std::string_view bytes, std::span<const GameListHashFill> fills);

    // Succeeds when `after` parses, has the entries of `before` in the same order, holds the values, and differs from `before` in nothing
    // but the filled elements.
    [[nodiscard]] static std::expected<void, GenericData::Error> Check(std::string_view before, std::string_view after,
                                                                       std::span<const GameListHashFill> fills);
};

} // namespace RetroManager
