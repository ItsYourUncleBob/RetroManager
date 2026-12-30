#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Error.h"
#include "Import/Legacy/LegacyBatoceraProject.h"
#include "Import/Legacy/LegacyContext.h"
#include "Import/Legacy/LegacyImportRequest.h"
#include "Import/Legacy/LegacyMergedSystem.h"
#include "Import/Legacy/LegacyReport.h"
#include "Import/Legacy/LegacyScraperProject.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Reads the old files, converts them and writes the new project, in slices so that a progress dialog stays alive and can cancel. The project is
// written into a hidden folder next to the chosen one, which is renamed only when the save worked: a cancel or a failure leaves nothing behind.
class LegacyImportRunner
{
public:
    enum class State
    {
        Running,
        Done,
        Failed,
        Cancelled
    };

    LegacyImportRunner(LegacyImportRequest request, const RetroSystemTable& table);
    ~LegacyImportRunner();
    LegacyImportRunner(const LegacyImportRunner&) = delete;
    LegacyImportRunner& operator=(const LegacyImportRunner&) = delete;

    // The reason an import cannot start (a missing or wrong file, a bad name, a folder that holds a project or is the folder of an old file), checked
    // without reading the files. Used by the dialog and again by the runner.
    [[nodiscard]] static std::expected<void, GenericData::Error> Validate(const LegacyImportRequest& request);
    // The hidden folder a project of this request is written to first.
    [[nodiscard]] static std::filesystem::path StagingFolder(const LegacyImportRequest& request);

    // One slice of the work. Returns the state; Running means call again.
    State Step();
    // Steps until the state is not Running.
    State RunAll();
    // Asks to stop: the next Step removes what was written and ends in Cancelled.
    void Cancel() { m_cancelRequested = true; }

    [[nodiscard]] State GetState() const { return m_state; }
    // What is being done, for the progress dialog.
    [[nodiscard]] const std::string& Label() const { return m_label; }
    // 0 to 1.
    [[nodiscard]] double Progress() const;
    // Set when the state is Failed.
    [[nodiscard]] const std::optional<GenericData::Error>& Failure() const { return m_failure; }
    [[nodiscard]] const LegacyReport& Report() const { return m_report; }
    // The `.rmproj` file of the finished import; empty until Done.
    [[nodiscard]] const std::filesystem::path& ProjectFile() const { return m_projectFile; }

private:
    enum class Stage
    {
        ReadGames,
        ReadScraper,
        Project,
        ScraperConfig,
        Mixes,
        Systems,
        ScrapedSystems,
        Finish,
        Save,
        Rename,
        Finished
    };

    void Fail(GenericData::Error error);
    void CleanUp();
    void Advance(Stage next);
    void SaveProject();
    void RenameStaging();

    LegacyImportRequest m_request;
    const RetroSystemTable& m_table;
    LegacyReport m_report;
    State m_state = State::Running;
    Stage m_stage = Stage::ReadGames;
    std::size_t m_index = 0;
    bool m_cancelRequested = false;
    bool m_stagingCreated = false;
    std::string m_label;
    std::optional<GenericData::Error> m_failure;
    std::filesystem::path m_projectFile;

    std::unique_ptr<LegacyBatoceraProject> m_games;
    std::unique_ptr<LegacyScraperProject> m_scraper;
    std::unique_ptr<LegacyContext> m_context;
    std::vector<LegacyMergedSystem> m_merged;
};

} // namespace RetroManager
