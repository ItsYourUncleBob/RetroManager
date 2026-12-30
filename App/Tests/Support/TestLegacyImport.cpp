#include "Support/TestLegacyImport.h"

#include <stdexcept>

#include "GDDescription.h"
#include "GDLoader.h"

namespace RetroManagerTests
{

const RetroManager::RetroSystemTable& TestLegacyImport::Table()
{
    static const RetroManager::RetroSystemTable table = [] {
        auto loaded = RetroManager::RetroSystemTable::Load(std::filesystem::path(RETRO_ASSETS_DIR) / "Data" / "Systems.json");
        if (!loaded)
            throw std::runtime_error("Systems.json did not load");
        return std::move(*loaded);
    }();
    return table;
}

std::filesystem::path TestLegacyImport::DataFile(const std::string& name)
{
    return std::filesystem::path(RETRO_TEST_DATA_DIR) / "Legacy" / name;
}

RetroManager::LegacyImportRequest TestLegacyImport::ExampleRequest(const std::filesystem::path& folder, bool withScraper)
{
    RetroManager::LegacyImportRequest request;
    request.batoceraFile = DataFile("Example.batoceraproj");
    if (withScraper)
        request.scraperFile = DataFile("Example.scraperproj");
    request.projectFolder = folder / "Imported";
    request.projectName = "Imported";
    return request;
}

std::unique_ptr<GenericData::GDDocument> TestLegacyImport::Load(const std::filesystem::path& projectFile)
{
    auto document = std::make_unique<GenericData::GDDocument>("Loaded");
    GenericData::GDLoader loader(GenericData::GDDescription::Instance());
    const auto loaded = loader.LoadProject(*document, projectFile);
    if (!loaded)
        throw std::runtime_error("the imported project did not load: " + loaded.error().ToString());
    return document;
}

} // namespace RetroManagerTests
