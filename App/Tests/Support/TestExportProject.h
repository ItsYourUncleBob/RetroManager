#pragma once

#include <filesystem>
#include <string>

#include "Data/Destinations/Destination.h"
#include "Export/ExportOptions.h"
#include "Export/ExportRequest.h"
#include "Export/ExportRunPlan.h"
#include "Export/ExportRunResult.h"
#include "Support/TestImportProject.h"

namespace RetroManagerTests
{

// A small project for the export tests: made-up sources written under the project's temporary folder, an import that fills the project
// from them, destinations that are folders of the same temporary area, and the export service. Nothing is written anywhere else.
class TestExportProject
{
public:
    explicit TestExportProject(const std::string& name);

    TestImportProject& Project() { return m_project; }
    // "<files>/<source>/roms/<system>/<relative>" with the text; its modification time is set to `time` (seconds since 1970) when it is not 0.
    void WriteSourceFile(const std::string& source, const std::string& system, const std::string& relative, const std::string& text, std::int64_t time = 1700000000);
    std::filesystem::path SourcePath(const std::string& source, const std::string& system, const std::string& relative);

    // A folder source ("files/<name>", ROMs and media) and the games it lists: runs Import Data once for the system.
    void AddFolderSource(const std::string& name);
    // A destination of the project whose folder is created here.
    RetroManager::Destination* AddDestination(const std::string& name);
    std::filesystem::path DestinationRoot(const std::string& name) const;
    // Runs Import Data for all systems.
    void ImportAll();

    RetroManager::ExportRequest Request(RetroManager::Destination* destination, RetroManager::ExportMode mode = RetroManager::ExportMode::Everything);
    // Plan, then execute that plan.
    RetroManager::ExportRunResult Export(RetroManager::Destination* destination, RetroManager::ExportMode mode = RetroManager::ExportMode::Everything,
                                         const RetroManager::ExportOptions& options = {});
    RetroManager::ExportRunPlan Plan(RetroManager::Destination* destination, RetroManager::ExportMode mode = RetroManager::ExportMode::Everything);

    // The text of a file of a destination, or "<missing>".
    static std::string ReadText(const std::filesystem::path& file);
    static bool Exists(const std::filesystem::path& file);

private:
    TestImportProject m_project;
};

} // namespace RetroManagerTests
