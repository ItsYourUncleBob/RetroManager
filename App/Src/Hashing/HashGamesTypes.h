#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Import/ImportProblem.h"
#include "UniqueId.h"

namespace RetroManager
{

// What to hash.
struct HashGamesRequest
{
    // The RetroSystem items; empty means every system of the project.
    std::vector<GenericData::UniqueId> systems;
    // False never writes into a source: the ROM index then sits beside the project (an application setting passes it through).
    bool mayWriteIntoSource = true;
};

// What hashing did.
struct HashGamesResult
{
    bool cancelled = false;
    bool failed = false;
    std::string error;
    // Games that had a ROM in a source and no MD5, files hashed now, files answered by the ROM index, files that failed.
    std::size_t gamesWanted = 0;
    std::size_t filesHashed = 0;
    std::size_t filesFromIndex = 0;
    std::size_t filesFailed = 0;
    // Games that got at least one hash, and the number of hash values written.
    std::size_t gamesUpdated = 0;
    std::size_t valuesSet = 0;
    // Hashes not written because the project changed meanwhile.
    std::size_t skipped = 0;
    // Games without an MD5 whose ROM is a playlist (.m3u): it is not hashed.
    std::size_t playlistsSkipped = 0;
    std::vector<ImportProblem> problems;

    [[nodiscard]] std::string SummaryText() const;
};

} // namespace RetroManager
