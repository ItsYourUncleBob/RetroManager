#pragma once

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "Error.h"

namespace RetroManager
{

// Puts new bytes into a gamelist.xml, keeping the old list beside it. The one way the application and RetroImageTool write a list
// that exists.
//
// The list must still hold `expected`. The old list is copied to "gamelist.xml.<stamp>.bak" (with a number added when that is taken),
// then the new bytes are written to "gamelist.xml.tmp", which replaces the list. A list that is a link, or a "gamelist.xml.tmp" that
// is already there, leaves everything as it is. On failure the old list stays. The caller checks the new bytes.
class GameListReplacer
{
public:
    GameListReplacer() = delete;

    // What is in the way of replacing the list: it is a link, or "gamelist.xml.tmp" is there. Writes nothing.
    [[nodiscard]] static std::expected<void, GenericData::Error> CheckClear(const std::filesystem::path& list);
    // The file name of the backup.
    [[nodiscard]] static std::expected<std::string, GenericData::Error> Replace(const std::filesystem::path& list, std::string_view expected,
                                                                                std::string_view replacement, std::string_view stamp);
    // A list where there is none. Never writes over a file.
    [[nodiscard]] static std::expected<void, GenericData::Error> Create(const std::filesystem::path& list, std::string_view bytes);
    // The bytes of a file as they are (a byte order mark stays); nothing when it cannot be read.
    [[nodiscard]] static std::optional<std::string> ReadBytes(const std::filesystem::path& file);
};

} // namespace RetroManager
