#pragma once

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "Hashing/ChecksumWanted.h"
#include "Hashing/RomHashRequest.h"

namespace RetroManager
{

// One system folder of a source with its game list, as Write Missing Checksums sees it.
struct ChecksumSystem
{
    std::string folderName;
    std::filesystem::path listFile;
    // The bytes of the list when it was looked at: a list that differs at write time is left alone.
    std::string listBytes;
    // <game> entries, and those with an empty or absent <crc32> or <md5>.
    std::size_t games = 0;
    std::size_t missing = 0;
    // The entries to fill, and one request per file they name.
    std::vector<ChecksumWanted> wanted;
    std::vector<RomHashRequest> requests;
    // The entries with a missing value that are not filled, by reason.
    std::map<std::string, std::size_t> leftOut;

    [[nodiscard]] std::size_t LeftOutCount() const
    {
        std::size_t count = 0;
        for (const auto& [reason, number] : leftOut)
            count += number;
        return count;
    }
};

} // namespace RetroManager
