#include "Import/Legacy/LegacyImportRunner.h"

#include <algorithm>
#include <exception>
#include <system_error>

#include "GDDescription.h"
#include "GDSerializer.h"
#include "Import/Legacy/LegacyBatoceraReader.h"
#include "Import/Legacy/LegacyConfigConverter.h"
#include "Import/Legacy/LegacyGamesConverter.h"
#include "Import/Legacy/LegacyMixConverter.h"
#include "Import/Legacy/LegacyProjectConverter.h"
#include "Import/Legacy/LegacyScrapedConverter.h"
#include "Import/Legacy/LegacyScraperReader.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::Error;

namespace fs = std::filesystem;

namespace
{

bool HasExtension(const fs::path& file, std::string_view extension)
{
    return GenericData::StringUtil::EqualsIgnoreCase(file.extension().string(), extension);
}

// A folder compared by what it is, not by how it was typed (case and separators on Windows).
std::string FolderKey(const fs::path& folder)
{
    std::error_code ec;
    fs::path canonical = fs::weakly_canonical(folder, ec);
    if (ec)
        canonical = folder.lexically_normal();
    std::string text = canonical.generic_string();
    while (text.size() > 1 && text.back() == '/')
        text.pop_back();
    return GenericData::StringUtil::ToLowerAscii(text);
}

bool IsValidName(const std::string& name)
{
    if (name.empty() || name != GenericData::StringUtil::Trim(name) || name.back() == '.')
        return false;
    return name.find_first_of("<>:\"/\\|?*") == std::string::npos &&
           std::none_of(name.begin(), name.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20; });
}

bool HoldsProject(const fs::path& folder)
{
    std::error_code ec;
    for (const fs::directory_entry& entry : fs::directory_iterator(folder, ec))
    {
        if (entry.is_regular_file(ec) && HasExtension(entry.path(), ".rmproj"))
            return true;
    }
    return false;
}

constexpr std::size_t kStages = 9;

} // namespace

LegacyImportRunner::LegacyImportRunner(LegacyImportRequest request, const RetroSystemTable& table) : m_request(std::move(request)), m_table(table)
{
    m_label = "Reading the game project";
}

LegacyImportRunner::~LegacyImportRunner()
{
    if (m_state == State::Running)
        CleanUp();
}

std::expected<void, Error> LegacyImportRunner::Validate(const LegacyImportRequest& request)
{
    std::error_code ec;
    if (request.batoceraFile.empty())
        return std::unexpected(Error("Choose the .batoceraproj file to import."));
    if (!HasExtension(request.batoceraFile, ".batoceraproj"))
        return std::unexpected(Error("The game project file must be a .batoceraproj file.", request.batoceraFile.string()));
    if (!fs::is_regular_file(request.batoceraFile, ec))
        return std::unexpected(Error("The game project file does not exist.", request.batoceraFile.string()));
    if (!request.scraperFile.empty())
    {
        if (!HasExtension(request.scraperFile, ".scraperproj"))
            return std::unexpected(Error("The scraper project file must be a .scraperproj file.", request.scraperFile.string()));
        if (!fs::is_regular_file(request.scraperFile, ec))
            return std::unexpected(Error("The scraper project file does not exist.", request.scraperFile.string()));
    }
    if (!IsValidName(request.projectName))
        return std::unexpected(Error("The project name must not be empty, must not start or end with a space or end with a dot, and must not contain "
                                     "any of < > : \" / \\ | ? *."));
    if (request.projectFolder.empty())
        return std::unexpected(Error("Choose the folder of the new project."));
    const std::string folderKey = FolderKey(request.projectFolder);
    for (const fs::path* old : {&request.batoceraFile, &request.scraperFile})
    {
        if (!old->empty() && FolderKey(old->parent_path()) == folderKey)
            return std::unexpected(Error("The folder of the old project files cannot be the folder of the new project. Choose another folder."));
    }
    if (fs::exists(request.projectFolder, ec))
    {
        if (!fs::is_directory(request.projectFolder, ec))
            return std::unexpected(Error("The chosen project folder is a file.", request.projectFolder.string()));
        if (HoldsProject(request.projectFolder))
            return std::unexpected(Error("The folder already holds a project. Choose another folder.", request.projectFolder.string()));
        if (!fs::is_empty(request.projectFolder, ec))
            return std::unexpected(Error("The folder is not empty. Choose a new or empty folder.", request.projectFolder.string()));
    }
    return {};
}

fs::path LegacyImportRunner::StagingFolder(const LegacyImportRequest& request)
{
    fs::path folder = request.projectFolder;
    while (!folder.empty() && !folder.has_filename())
        folder = folder.parent_path();
    return folder.parent_path() / ("." + folder.filename().string() + ".importing");
}

double LegacyImportRunner::Progress() const
{
    if (m_state == State::Done)
        return 1.0;
    double within = 0.0;
    if (m_stage == Stage::Systems && !m_merged.empty())
        within = static_cast<double>(m_index) / static_cast<double>(m_merged.size());
    else if (m_stage == Stage::ScrapedSystems && m_scraper != nullptr && !m_scraper->systems.empty())
        within = static_cast<double>(m_index) / static_cast<double>(m_scraper->systems.size());
    return std::min(1.0, (static_cast<double>(m_stage) + within) / static_cast<double>(kStages));
}

void LegacyImportRunner::Advance(Stage next)
{
    m_stage = next;
    m_index = 0;
}

void LegacyImportRunner::CleanUp()
{
    m_context.reset();
    m_games.reset();
    m_scraper.reset();
    if (m_stagingCreated)
    {
        std::error_code ec;
        fs::remove_all(StagingFolder(m_request), ec);
        m_stagingCreated = false;
    }
}

void LegacyImportRunner::Fail(Error error)
{
    CleanUp();
    m_failure = std::move(error);
    m_state = State::Failed;
}

LegacyImportRunner::State LegacyImportRunner::RunAll()
{
    while (Step() == State::Running)
    {
    }
    return m_state;
}

LegacyImportRunner::State LegacyImportRunner::Step()
{
    if (m_state != State::Running)
        return m_state;
    if (m_cancelRequested)
    {
        CleanUp();
        m_state = State::Cancelled;
        return m_state;
    }
    try
    {
        const bool hasScraper = !m_request.scraperFile.empty();
        switch (m_stage)
        {
        case Stage::ReadGames:
        {
            if (const std::expected<void, Error> valid = Validate(m_request); !valid)
            {
                Fail(valid.error());
                break;
            }
            std::expected<LegacyBatoceraProject, Error> read = LegacyBatoceraReader::Read(m_request.batoceraFile, m_report);
            if (!read)
            {
                Fail(read.error());
                break;
            }
            m_games = std::make_unique<LegacyBatoceraProject>(std::move(*read));
            m_label = hasScraper ? "Reading the scraper project" : "Creating the project";
            Advance(hasScraper ? Stage::ReadScraper : Stage::Project);
            break;
        }
        case Stage::ReadScraper:
        {
            std::expected<LegacyScraperProject, Error> read = LegacyScraperReader::Read(m_request.scraperFile, m_report);
            if (!read)
            {
                Fail(read.error());
                break;
            }
            m_scraper = std::make_unique<LegacyScraperProject>(std::move(*read));
            m_label = "Creating the project";
            Advance(Stage::Project);
            break;
        }
        case Stage::Project:
        {
            m_context = std::make_unique<LegacyContext>(m_table, m_report);
            LegacyProjectConverter::Create(*m_context, m_request.projectName);
            m_report.Converted("BatoceraProject");
            m_report.Converted("BatoceraConfig");
            if (m_scraper != nullptr)
                m_report.Converted("RetroScraperProject");
            if (m_games->platforms > 0)
                m_report.NotCarried("BatoceraPlatform", "a system exists in the new project because it has games; the platform list is not needed", {},
                                    m_games->platforms);
            LegacyProjectConverter::AddSources(*m_context, m_games->sources);
            LegacyProjectConverter::AddDestinations(*m_context, m_scraper ? m_scraper->outputGameLocationRoot : std::string(), m_games->targetRomsPath);
            LegacyProjectConverter::Folders(*m_context, m_games->pixelcadeMarqueesSourcePath, m_scraper ? m_scraper->imageCacheRoot : std::string(),
                                            m_scraper != nullptr);
            if (m_scraper != nullptr && !m_scraper->referenceGameLocationRoot.empty())
                m_report.NotCarried("RetroScraperProject.ReferenceGameLocationRoot", "the new project has no such folder", m_scraper->referenceGameLocationRoot);
            m_merged = LegacyGamesConverter::Group(*m_context, *m_games);
            m_label = m_scraper ? "Converting the scraper configuration" : "Converting the systems and games";
            Advance(m_scraper ? Stage::ScraperConfig : Stage::Systems);
            break;
        }
        case Stage::ScraperConfig:
            LegacyConfigConverter::Convert(*m_context, m_scraper->configs);
            m_label = "Converting the mixes";
            Advance(Stage::Mixes);
            break;
        case Stage::Mixes:
            LegacyMixConverter::Convert(*m_context, m_scraper->mixes);
            m_label = "Converting the systems and games";
            Advance(Stage::Systems);
            break;
        case Stage::Systems:
            if (m_index < m_merged.size())
            {
                m_label = "Converting " + m_merged[m_index].info->id;
                LegacyGamesConverter::ConvertSystem(*m_context, m_merged[m_index]);
                ++m_index;
                break;
            }
            m_label = "Converting the scraped media";
            Advance(m_scraper ? Stage::ScrapedSystems : Stage::Finish);
            break;
        case Stage::ScrapedSystems:
            if (m_index < m_scraper->systems.size())
            {
                LegacyScrapedConverter::ConvertSystem(*m_context, m_scraper->systems[m_index]);
                ++m_index;
                break;
            }
            Advance(Stage::Finish);
            break;
        case Stage::Finish:
            LegacyProjectConverter::Finish(*m_context);
            m_games.reset();
            m_scraper.reset();
            m_merged.clear();
            m_label = "Saving the project";
            Advance(Stage::Save);
            break;
        case Stage::Save:
            SaveProject();
            break;
        case Stage::Rename:
            RenameStaging();
            break;
        case Stage::Finished:
            break;
        }
    }
    catch (const std::exception& e)
    {
        Fail(Error(std::string("The import failed: ") + e.what()));
    }
    return m_state;
}

void LegacyImportRunner::SaveProject()
{
    std::error_code ec;
    const fs::path staging = StagingFolder(m_request);
    fs::remove_all(staging, ec);
    fs::create_directories(staging, ec);
    if (ec)
    {
        Fail(Error("The project folder could not be created: " + ec.message(), staging.string()));
        return;
    }
    m_stagingCreated = true;
    m_context->document->SetPath(staging / (m_request.projectName + ".rmproj"));
    const std::expected<void, Error> saved = GenericData::GDSerializer(GenericData::GDDescription::Instance()).Save(*m_context->document);
    if (!saved)
    {
        Fail(saved.error());
        return;
    }
    m_context.reset();
    m_label = "Finishing";
    Advance(Stage::Rename);
}

void LegacyImportRunner::RenameStaging()
{
    std::error_code ec;
    const fs::path staging = StagingFolder(m_request);
    if (fs::exists(m_request.projectFolder, ec))
        fs::remove(m_request.projectFolder, ec); // an empty folder (Validate); fails when it is not
    fs::rename(staging, m_request.projectFolder, ec);
    if (ec)
    {
        Fail(Error("The project folder could not be put in place: " + ec.message(), m_request.projectFolder.string()));
        return;
    }
    m_stagingCreated = false;
    m_projectFile = m_request.projectFolder / (m_request.projectName + ".rmproj");
    m_stage = Stage::Finished;
    m_state = State::Done;
}

} // namespace RetroManager
