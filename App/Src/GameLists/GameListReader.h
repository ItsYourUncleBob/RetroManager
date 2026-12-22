#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <span>
#include <string_view>

#include "Error.h"
#include "GameLists/GameListResult.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// Reads a gamelist.xml (from the old GameListReader, on the library's XmlDocument).
//
// A file that is not well-formed XML, or whose root is not <gameList>, is an Error that names the file and the line. A problem inside one entry (a
// number that is not one, an entry without a path) does not stop the reading: the entry is in the list and the problem is in the
// result's list. Tolerated: a UTF-8 byte order mark, missing and empty tags, <folder> entries, the id and source attributes of <game>,
// "true"/"false"/"1"/"0", entities and CDATA, tags in any case, a missing <provider>.
//
// Every function is safe from several threads (no shared state).
class GameListReader
{
public:
    GameListReader() = delete;

    // The gamelist at a share path of a disk image or a folder. `sharePath` is usually SystemDirectory(system) + "/gamelist.xml".
    [[nodiscard]] static std::expected<GameListResult, GenericData::Error> Load(const FileSource& source, std::string_view sharePath);
    // A gamelist on the local disk.
    [[nodiscard]] static std::expected<GameListResult, GenericData::Error> LoadFile(const std::filesystem::path& path);
    // The text of a gamelist, in memory (tests, game lists from other places). `sourceName` is only put into an Error.
    [[nodiscard]] static std::expected<GameListResult, GenericData::Error> LoadText(std::string_view text, std::string_view sourceName = {});
    [[nodiscard]] static std::expected<GameListResult, GenericData::Error> LoadBytes(std::span<const std::byte> bytes, std::string_view sourceName = {});

    // The largest gamelist.xml that Load reads (512 MiB).
    static constexpr std::uint64_t MaxFileBytes = 512ull * 1024 * 1024;
};

} // namespace RetroManager
