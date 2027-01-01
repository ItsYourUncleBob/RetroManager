#pragma once

#include <expected>
#include <string_view>
#include <vector>

#include "Error.h"
#include "GameLists/GameListElement.h"

namespace RetroManager
{

// Where the elements of a gamelist.xml are in its bytes, for changes that leave every other byte as it is.
class GameListMarkup
{
public:
    GameListMarkup() = delete;

    // An Error when the bytes are not UTF-8 text or declare another encoding.
    [[nodiscard]] static std::expected<void, GenericData::Error> CheckEncoding(std::string_view bytes);

    // The elements of a well-formed document with a <gameList> root; the root is the first. A document type declaration is not
    // accepted.
    [[nodiscard]] static std::expected<std::vector<GameListElement>, GenericData::Error> Scan(std::string_view bytes);

    static bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
};

} // namespace RetroManager
