#pragma once

#include <cstddef>
#include <filesystem>

#include "Import/Legacy/LegacyImportRequest.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManagerTests
{

// Writes made-up old project files of any size: `systems` systems of the table with `gamesPerSystem` games each, and a scraper game with three media
// records for each game. Only for measurements and scale tests. No instances.
class TestLegacyLarge
{
public:
    TestLegacyLarge() = delete;

    // The request for the files written into `folder` (the new project goes to `folder`/Imported).
    static RetroManager::LegacyImportRequest Write(const std::filesystem::path& folder, const RetroManager::RetroSystemTable& table, std::size_t systems,
                                                   std::size_t gamesPerSystem);
};

} // namespace RetroManagerTests
