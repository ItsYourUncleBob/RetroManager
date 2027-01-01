#pragma once

#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

#include "Error.h"
#include "GameLists/GameListHashFill.h"

namespace RetroManager
{

// Writes checksums into one gamelist.xml. The new bytes come from GameListHashEditor, which checks them; the list is replaced by
// GameListReplacer, which keeps the old list beside it and says when it leaves everything as it is.
class ChecksumListWriter
{
public:
    ChecksumListWriter() = delete;

    // The file name of the backup. May run on a worker.
    [[nodiscard]] static std::expected<std::string, GenericData::Error> Write(const std::filesystem::path& list, std::string_view expected,
                                                                              std::span<const GameListHashFill> fills, std::string_view stamp);
    // Now in local time as "YYYYMMDD-HHMMSS".
    [[nodiscard]] static std::string Stamp();
};

} // namespace RetroManager
