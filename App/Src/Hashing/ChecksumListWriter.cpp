#include "Hashing/ChecksumListWriter.h"

#include <chrono>
#include <ctime>
#include <format>

#include "GameLists/GameListHashEditor.h"
#include "GameLists/GameListReplacer.h"

namespace RetroManager
{

namespace fs = std::filesystem;
using GenericData::Error;

std::string ChecksumListWriter::Stamp()
{
    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
    localtime_s(&local, &now);
    return std::format("{:04}{:02}{:02}-{:02}{:02}{:02}", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec);
}

std::expected<std::string, Error> ChecksumListWriter::Write(const fs::path& list, std::string_view expected, std::span<const GameListHashFill> fills,
                                                            std::string_view stamp)
{
    const std::expected<std::string, Error> filled = GameListHashEditor::Fill(expected, fills);
    if (!filled)
        return std::unexpected(Error(filled.error()).WithContext("gamelist.xml is left alone"));
    return GameListReplacer::Replace(list, expected, *filled, stamp);
}

} // namespace RetroManager
