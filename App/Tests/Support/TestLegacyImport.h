#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "GDDocument.h"
#include "Import/Legacy/LegacyImportRunner.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManagerTests
{

// The made-up old project files of App/Tests/Data/Legacy and the way tests run an import over them. No instances.
class TestLegacyImport
{
public:
    TestLegacyImport() = delete;

    // The shipped system table.
    static const RetroManager::RetroSystemTable& Table();
    // A file of App/Tests/Data/Legacy.
    static std::filesystem::path DataFile(const std::string& name);
    // A request for the example files (the scraper project only when `withScraper`) into `folder`/Imported.
    static RetroManager::LegacyImportRequest ExampleRequest(const std::filesystem::path& folder, bool withScraper);
    // Loads the saved project of a finished import.
    static std::unique_ptr<GenericData::GDDocument> Load(const std::filesystem::path& projectFile);
};

} // namespace RetroManagerTests
