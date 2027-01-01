#include "Views/RetroScrapeCommands.h"

#include <chrono>
#include <filesystem>
#include <format>

#include "Application/GDEEditorApplication.h"
#include "Commands/GDECommandRegistry.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperData.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "GDDocument.h"
#include "GDSelection.h"
#include "Log.h"
#include "Menus/GDEMenuModel.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/LaunchBox/LaunchBoxFiles.h"
#include "Scraper/Media/AlternativesFetch.h"
#include "Scraper/Media/BulkClassifyList.h"
#include "Scraper/Media/MediaMaintenanceText.h"
#include "Scraper/Metadata/MetadataApplier.h"
#include "Scraper/Metadata/MetadataReportText.h"
#include "Scraper/Metadata/MetadataRunner.h"
#include "Scraper/Metadata/MetadataSnapshotBuilder.h"
#include "Scraper/Metadata/MetadataUserOrigins.h"
#include "Scraper/Pixelcade/PixelcadeReviewList.h"
#include "Scraper/Scrape/ScrapeLogText.h"
#include "Scraper/Scrape/ScrapeReport.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"
#include "Systems/RetroSystemTableService.h"
#include "Tree/GDEProjectTree.h"
#include "Views/Jobs/LaunchBoxDownloadJob.h"
#include "Views/Jobs/MediaCacheVerifyJob.h"
#include "Views/Jobs/MetadataRunJob.h"
#include "Views/Jobs/RetroJobLog.h"
#include "Views/Jobs/ScrapeRunJob.h"
#include "Views/Jobs/ScreenScraperCacheFillJob.h"
#include "Views/RetroBulkClassifyDialog.h"
#include "Views/RetroCommandRegistration.h"
#include "Views/RetroPixelcadeReviewDialog.h"
#include "Views/RetroScreenScraperAccountDialog.h"
#include "Views/RetroServiceCommands.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

// The system id of a RetroSystem: its System property, else its name.
std::string SystemIdOf(const RetroSystem& system)
{
    return system.System().empty() ? system.Name() : system.System();
}

// The project's ScraperConfig, or null.
const ScraperConfig* FindScraperConfig(const GDDocument& document)
{
    for (const auto& child : document.Root()->Children())
        if (const auto* scraper = dynamic_cast<const ScraperData*>(child.get()))
            for (const auto& sub : scraper->Children())
                if (const auto* config = dynamic_cast<const ScraperConfig*>(sub.get()))
                    return config;
    return nullptr;
}

} // namespace

RetroScrapeCommands::RetroScrapeCommands(GDEEditorApplication& editor, RetroServiceCommands& services) : m_editor(editor), m_services(services)
{
    // No default chords: the user binds the ones wanted in the keymap.
    Register(editor, ScrapeProjectId, "Scrape Project", "Fill the images of the scraper configuration for every included game of the project, from the scrape cache first, then LaunchBox and ScreenScraper",
             &RetroScrapeCommands::ScrapeProject, &RetroScrapeCommands::CanScrapeProject);
    Register(editor, ScrapeSystemId, "Scrape System", "Scrape the included games of the selected system (or of the system of the selected game)", &RetroScrapeCommands::ScrapeSystem,
             &RetroScrapeCommands::CanScrapeSystem);
    Register(editor, ScrapeGameId, "Scrape Game", "Scrape the selected game or games, included or not", &RetroScrapeCommands::ScrapeGame, &RetroScrapeCommands::CanScrapeGame);
    Register(editor, ScrapeSystemImagesId, "Scrape System Images",
             "Scrape the images of the selected system itself (its logo and the like); with no system selected, of every system", &RetroScrapeCommands::ScrapeSystemImages,
             &RetroScrapeCommands::CanScrapeSystemImages);
    Register(editor, ScrapeMetadataProjectId, "Scrape Project Metadata",
             "Fill the text of every included game of the project (description, release date, developer, publisher, genre, players, rating, family; the name only when "
             "ScrapeGameNames is on) from ScreenScraper and LaunchBox, as the metadata source of the scraper configuration says. A value you typed is never replaced; "
             "Forget User Edits gives it back to the scrape",
             &RetroScrapeCommands::ScrapeMetadataProject, &RetroScrapeCommands::CanScrapeMetadataProject);
    Register(editor, ScrapeMetadataSystemId, "Scrape System Metadata",
             "Fill the text of the included games of the selected system (or of the system of the selected game); a value you typed is never replaced",
             &RetroScrapeCommands::ScrapeMetadataSystem, &RetroScrapeCommands::CanScrapeMetadataSystem);
    Register(editor, ScrapeMetadataGameId, "Scrape Game Metadata", "Fill the text of the selected game or games, included or not; a value you typed is never replaced",
             &RetroScrapeCommands::ScrapeMetadataGame, &RetroScrapeCommands::CanScrapeMetadataGame);
    Register(editor, ForgetUserEditsId, "Forget User Edits",
             "Give the text fields of the selected games that you typed back to the scrape: the values stay, and the next Scrape Metadata may replace them",
             &RetroScrapeCommands::ForgetUserEdits, &RetroScrapeCommands::CanForgetUserEdits);
    Register(editor, FillScreenScraperCacheId, "Fill ScreenScraper Cache",
             "Ask ScreenScraper about every included game of the project (or of the selected system) that is not in the scrape cache yet; the answers that are there are "
             "left as they are (Update ScreenScraper Cache asks again about the old ones); no image is downloaded",
             &RetroScrapeCommands::FillScreenScraperCache, &RetroScrapeCommands::CanFillScreenScraperCache);
    Register(editor, UpdateScreenScraperCacheId, "Update ScreenScraper Cache",
             "Like Fill ScreenScraper Cache, and also ask again about the games whose cached answer is older than the number of days of the scraper configuration "
             "(ScreenScraperCacheRefreshDays); the old answer stays until the new one arrives; no image is downloaded",
             &RetroScrapeCommands::UpdateScreenScraperCache, &RetroScrapeCommands::CanUpdateScreenScraperCache);
    Register(editor, DownloadLaunchBoxDataId, "Download LaunchBox Data",
             "Download the LaunchBox metadata (about 100 MB), unpack it into the scrape cache and build its index; the data that is there is replaced only after a complete download",
             &RetroScrapeCommands::DownloadLaunchBoxData, &RetroScrapeCommands::CanDownloadLaunchBoxData);
    Register(editor, BulkClassifyId, "Bulk Classify...",
             "Look at one image slot of every included game of the selected system (or of the selected games), page by page, and choose, replace or lock the images",
             &RetroScrapeCommands::BulkClassify, &RetroScrapeCommands::CanBulkClassify);
    Register(editor, ReviewPixelcadeMatchesId, "Review Pixelcade Matches...",
             "List the Pixelcade marquees that match a game only roughly (not sure enough to use on their own), page by page, and accept or skip them; an accepted "
             "marquee is used where it is and locked. The folder is ScraperConfig.PixelcadeMarqueesPath",
             &RetroScrapeCommands::ReviewPixelcadeMatches, &RetroScrapeCommands::CanReviewPixelcadeMatches);
    Register(editor, ReevaluateBestMatchesId, "Re-evaluate Best Matches",
             "Rank the pictures in the cache again for the slots of the project (or of the selected system or games) that use a dimension search, and retry the slots a "
             "fallback filled; locked and pinned slots are left alone and a slot whose best picture stays is not touched",
             &RetroScrapeCommands::ReevaluateBestMatches, &RetroScrapeCommands::CanReevaluateBestMatches);
    Register(editor, VerifyMediaCacheId, "Verify Media Cache",
             "Remove the records of the scrape cache whose file is missing, after a question; no file is deleted and the project is not changed, but the report lists "
             "the nodes of the project that point at a missing file",
             &RetroScrapeCommands::VerifyMediaCache, &RetroScrapeCommands::CanVerifyMediaCache);
    Register(editor, ScreenScraperAccountId, "ScreenScraper Account...", "The ScreenScraper user name and password: test them, save them or remove them",
             &RetroScrapeCommands::ShowAccountDialog, &RetroScrapeCommands::CanShowAccountDialog);
    m_services.Jobs().JobEnded.Connect(this, &RetroScrapeCommands::OnJobEnded);
    m_services.Jobs().JobAbandoned.Connect(this, &RetroScrapeCommands::OnJobAbandoned);

    if (GDEProjectTree* tree = editor.ProjectTree())
    {
        for (const std::string_view id : {ScrapeProjectId, ScrapeMetadataProjectId, FillScreenScraperCacheId})
            tree->AddContextCommand(std::string(id), std::string(SystemsClassName));
        for (const std::string_view id : {ScrapeSystemId, ScrapeSystemImagesId, ScrapeMetadataSystemId, FillScreenScraperCacheId, BulkClassifyId})
            tree->AddContextCommand(std::string(id), std::string(SystemClassName));
        for (const std::string_view id : {ScrapeGameId, ScrapeMetadataGameId, ForgetUserEditsId})
            tree->AddContextCommand(std::string(id), std::string(GameClassName));
    }
}

RetroScrapeCommands::~RetroScrapeCommands() = default;

void RetroScrapeCommands::Register(GDEEditorApplication& editor, std::string_view id, const char* label, const char* description, void (RetroScrapeCommands::*run)(),
                                   bool (RetroScrapeCommands::*can)() const)
{
    GDECommand* command = RetroCommandRegistration::Obtain(editor.Application().Commands(), std::string(id), label, description);
    command->Bind(this, run, can);
}

void RetroScrapeCommands::BuildMenu(GDEMenuModel& model) const
{
    GDEMenuModel submenu;
    submenu.AddCommand(std::string(ScrapeProjectId));
    submenu.AddCommand(std::string(ScrapeSystemId));
    submenu.AddCommand(std::string(ScrapeGameId));
    submenu.AddCommand(std::string(ScrapeSystemImagesId));
    submenu.AddSeparator();
    submenu.AddCommand(std::string(ScrapeMetadataProjectId));
    submenu.AddCommand(std::string(ScrapeMetadataSystemId));
    submenu.AddCommand(std::string(ScrapeMetadataGameId));
    submenu.AddCommand(std::string(ForgetUserEditsId));
    submenu.AddSeparator();
    submenu.AddCommand(std::string(FillScreenScraperCacheId));
    submenu.AddCommand(std::string(DownloadLaunchBoxDataId));
    submenu.AddSeparator();
    submenu.AddCommand(std::string(BulkClassifyId));
    submenu.AddCommand(std::string(ReviewPixelcadeMatchesId));
    submenu.AddSeparator();
    submenu.AddCommand(std::string(ReevaluateBestMatchesId));
    submenu.AddCommand(std::string(VerifyMediaCacheId));
    submenu.AddCommand(std::string(UpdateScreenScraperCacheId));
    submenu.AddSeparator();
    submenu.AddCommand(std::string(ScreenScraperAccountId));
    model.AddSubmenu(std::string(MenuTitle), submenu);
}

void RetroScrapeCommands::SetEnvironment(ScrapeEnvironment environment)
{
    m_environment = std::move(environment);
    m_hasEnvironment = true;
}

const ScrapeEnvironment& RetroScrapeCommands::Environment()
{
    if (!m_hasEnvironment)
    {
        m_environment = ScrapeEnvironment::Real();
        m_hasEnvironment = true;
    }
    return m_environment;
}

// --- what a command may do now -------------------------------------------------------------

bool RetroScrapeCommands::HasCacheFolder() const
{
    const GDDocument* document = m_editor.Documents().Current();
    const auto* project = document != nullptr ? dynamic_cast<const RetroProject*>(document->Root()) : nullptr;
    return project != nullptr && !project->ScrapeCacheRoot().empty();
}

bool RetroScrapeCommands::CanRun() const
{
    return m_stage == Stage::Idle && m_services.IsIdle() && HasCacheFolder();
}

RetroSystem* RetroScrapeCommands::TargetSystem() const
{
    for (GDObject* object : m_editor.Selection().Objects())
    {
        if (auto* system = dynamic_cast<RetroSystem*>(object))
            return system;
        if (auto* game = dynamic_cast<RetroGame*>(object))
            if (auto* parent = dynamic_cast<RetroSystem*>(game->Owner()))
                return parent;
    }
    return nullptr;
}

std::vector<RetroGame*> RetroScrapeCommands::SelectedGames() const
{
    std::vector<RetroGame*> games;
    for (GDObject* object : m_editor.Selection().Objects())
        if (auto* game = dynamic_cast<RetroGame*>(object))
            games.push_back(game);
    return games;
}

bool RetroScrapeCommands::CanScrapeProject() const
{
    return CanRun();
}

bool RetroScrapeCommands::CanScrapeSystem() const
{
    return CanRun() && TargetSystem() != nullptr;
}

bool RetroScrapeCommands::CanScrapeGame() const
{
    return CanRun() && !SelectedGames().empty();
}

bool RetroScrapeCommands::CanScrapeSystemImages() const
{
    return CanRun();
}

bool RetroScrapeCommands::CanScrapeMetadataSystem() const
{
    return CanRun() && TargetSystem() != nullptr;
}

bool RetroScrapeCommands::CanScrapeMetadataGame() const
{
    return CanRun() && !SelectedGames().empty();
}

bool RetroScrapeCommands::CanForgetUserEdits() const
{
    if (m_stage != Stage::Idle || !m_services.IsIdle() || m_editor.Documents().Current() == nullptr)
        return false;
    for (const RetroGame* game : SelectedGames())
        if (MetadataUserOrigins::UserFieldCount(*game) != 0)
            return true;
    return false;
}

bool RetroScrapeCommands::CanFillScreenScraperCache() const
{
    return CanRun();
}

bool RetroScrapeCommands::CanDownloadLaunchBoxData() const
{
    return CanRun();
}

bool RetroScrapeCommands::CanUpdateScreenScraperCache() const
{
    return CanRun();
}

bool RetroScrapeCommands::CanBulkClassify() const
{
    if (!CanRun() || m_bulk != nullptr)
        return false;
    for (const GDObject* object : m_editor.Selection().Objects())
        if (dynamic_cast<const RetroSystem*>(object) != nullptr || dynamic_cast<const RetroGame*>(object) != nullptr)
            return true;
    return false;
}

bool RetroScrapeCommands::CanReviewPixelcadeMatches() const
{
    return CanRun() && m_review == nullptr && m_bulk == nullptr;
}

bool RetroScrapeCommands::CanReevaluateBestMatches() const
{
    return CanRun();
}

bool RetroScrapeCommands::CanVerifyMediaCache() const
{
    return CanRun();
}

bool RetroScrapeCommands::CanShowAccountDialog() const
{
    return m_stage == Stage::Idle && !m_services.Jobs().IsBusy();
}

// --- the commands --------------------------------------------------------------------------

void RetroScrapeCommands::ScrapeProject()
{
    if (!CanScrapeProject())
        return;
    ScrapeScopeRequest request;
    request.scope = ScrapeScope::Project;
    BeginScrape(std::move(request), "Scrape Project");
}

void RetroScrapeCommands::ScrapeSystem()
{
    if (!CanScrapeSystem())
        return;
    const RetroSystem* system = TargetSystem();
    ScrapeScopeRequest request;
    request.scope = ScrapeScope::System;
    request.systemId = SystemIdOf(*system);
    BeginScrape(std::move(request), std::format("Scrape System ({})", SystemIdOf(*system)));
}

void RetroScrapeCommands::ScrapeGame()
{
    if (!CanScrapeGame())
        return;
    const std::vector<RetroGame*> games = SelectedGames();
    ScrapeScopeRequest request;
    request.scope = ScrapeScope::Games;
    for (const RetroGame* game : games)
        request.gameIds.push_back(game->Id());
    BeginScrape(std::move(request), games.size() == 1 ? std::format("Scrape Game ({})", games.front()->Name()) : std::format("Scrape {} Games", games.size()));
}

void RetroScrapeCommands::ScrapeGameOf(const RetroGame& game)
{
    if (!CanScrapeGameOf())
        return;
    ScrapeScopeRequest request;
    request.scope = ScrapeScope::Games;
    request.gameIds.push_back(game.Id());
    BeginScrape(std::move(request), std::format("Scrape Game ({})", game.Name()));
}

bool RetroScrapeCommands::BeginExternalRun()
{
    if (!CanRun())
        return false;
    m_stage = Stage::External;
    return true;
}

void RetroScrapeCommands::EndExternalRun()
{
    if (m_stage != Stage::External)
        return;
    m_stage = Stage::Idle;
    CacheChanged.Emit();
}

void RetroScrapeCommands::ScrapeSystemImages()
{
    if (!CanScrapeSystemImages())
        return;
    const RetroSystem* system = TargetSystem();
    ScrapeScopeRequest request;
    request.scope = ScrapeScope::SystemImages;
    if (system != nullptr)
        request.systemId = SystemIdOf(*system);
    BeginScrape(std::move(request), std::format("Scrape System Images ({})", system != nullptr ? SystemIdOf(*system) : std::string("all systems")));
}

void RetroScrapeCommands::ScrapeMetadataProject()
{
    if (!CanScrapeMetadataProject())
        return;
    ScrapeScopeRequest request;
    request.scope = ScrapeScope::Project;
    BeginMetadata(std::move(request), "Scrape Project Metadata");
}

void RetroScrapeCommands::ScrapeMetadataSystem()
{
    if (!CanScrapeMetadataSystem())
        return;
    const RetroSystem* system = TargetSystem();
    ScrapeScopeRequest request;
    request.scope = ScrapeScope::System;
    request.systemId = SystemIdOf(*system);
    BeginMetadata(std::move(request), std::format("Scrape System Metadata ({})", SystemIdOf(*system)));
}

void RetroScrapeCommands::ScrapeMetadataGame()
{
    if (!CanScrapeMetadataGame())
        return;
    const std::vector<RetroGame*> games = SelectedGames();
    ScrapeScopeRequest request;
    request.scope = ScrapeScope::Games;
    for (const RetroGame* game : games)
        request.gameIds.push_back(game->Id());
    BeginMetadata(std::move(request), games.size() == 1 ? std::format("Scrape Game Metadata ({})", games.front()->Name()) : std::format("Scrape Metadata of {} Games", games.size()));
}

void RetroScrapeCommands::ForgetUserEdits()
{
    if (!CanForgetUserEdits())
        return;
    const MetadataUserOrigins::ForgetResult result = MetadataUserOrigins::Forget(m_editor.Stack(), SelectedGames());
    const std::string text = result.games == 0 ? std::string("Forget User Edits: no selected game has a text field that you typed")
                                                : std::format("Forget User Edits: {} field(s) of {} game(s) go back to the scrape; the values stay", result.fields, result.games);
    Report(text, text);
}

void RetroScrapeCommands::FillScreenScraperCache()
{
    if (!CanFillScreenScraperCache())
        return;
    const RetroSystem* system = TargetSystem();
    ScrapeScopeRequest request;
    if (system != nullptr)
    {
        request.scope = ScrapeScope::System;
        request.systemId = SystemIdOf(*system);
    }
    else
        request.scope = ScrapeScope::Project;
    BeginFill(std::move(request), std::format("Fill ScreenScraper Cache ({})", system != nullptr ? SystemIdOf(*system) : std::string("project")));
}

void RetroScrapeCommands::UpdateScreenScraperCache()
{
    if (!CanUpdateScreenScraperCache())
        return;
    const RetroSystem* system = TargetSystem();
    ScrapeScopeRequest request;
    if (system != nullptr)
    {
        request.scope = ScrapeScope::System;
        request.systemId = SystemIdOf(*system);
    }
    else
        request.scope = ScrapeScope::Project;
    BeginFill(std::move(request), std::format("Update ScreenScraper Cache ({})", system != nullptr ? SystemIdOf(*system) : std::string("project")), true);
}

void RetroScrapeCommands::BulkClassify()
{
    if (!CanBulkClassify())
        return;
    GDDocument* document = m_editor.Documents().Current();
    const std::vector<const RetroGame*> games = BulkClassifyList::GamesFor(*document, m_editor.Selection().Objects());
    std::vector<UniqueId> ids;
    ids.reserve(games.size());
    for (const RetroGame* game : games)
        ids.push_back(game->Id());
    std::string title;
    const std::vector<RetroGame*> selectedGames = SelectedGames();
    if (!selectedGames.empty() && TargetSystem() != nullptr && dynamic_cast<const RetroSystem*>(m_editor.Selection().Objects().front()) == nullptr)
        title = selectedGames.size() == 1 ? std::format("{} ({})", selectedGames.front()->Name(), SystemIdOf(*TargetSystem())) : std::format("{} games", ids.size());
    else if (const RetroSystem* system = TargetSystem())
        title = SystemIdOf(*system);
    m_bulk = m_editor.Application().AddWindow(std::make_unique<RetroBulkClassifyDialog>(m_editor, *this, std::move(ids), std::move(title)));
    m_bulkClosed = m_bulk->Closed.Connect(this, &RetroScrapeCommands::OnBulkClosed);
    m_bulk->Open();
}

void RetroScrapeCommands::OnBulkClosed(GDEDialogResult result)
{
    (void)result;
    m_bulk = nullptr;
}

void RetroScrapeCommands::ReviewPixelcadeMatches()
{
    if (!CanReviewPixelcadeMatches())
        return;
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr || !RetroSystemTableService::HasTable())
        return;
    // The selected games, else the selected system, else the project (the included games, as a scrape does).
    ScrapeScopeRequest request;
    const std::vector<RetroGame*> games = SelectedGames();
    if (!games.empty())
    {
        request.scope = ScrapeScope::Games;
        for (const RetroGame* game : games)
            request.gameIds.push_back(game->Id());
    }
    else if (const RetroSystem* system = TargetSystem())
    {
        request.scope = ScrapeScope::System;
        request.systemId = SystemIdOf(*system);
    }
    else
        request.scope = ScrapeScope::Project;
    auto report = PixelcadeReviewList::Build(*document, RetroSystemTableService::Table(), request);
    if (!report)
    {
        Fail("Review Pixelcade Matches", report.error().ToString());
        return;
    }
    m_review = m_editor.Application().AddWindow(std::make_unique<RetroPixelcadeReviewDialog>(m_editor, *this, std::move(*report)));
    m_reviewClosed = m_review->Closed.Connect(this, &RetroScrapeCommands::OnReviewClosed);
    m_review->Open();
}

void RetroScrapeCommands::OnReviewClosed(GDEDialogResult result)
{
    (void)result;
    m_review = nullptr;
}

void RetroScrapeCommands::ReevaluateBestMatches()
{
    if (!CanReevaluateBestMatches())
        return;
    ScrapeScopeRequest request;
    std::string command = "Re-evaluate Best Matches";
    const std::vector<RetroGame*> games = SelectedGames();
    if (!games.empty())
    {
        request.scope = ScrapeScope::Games;
        for (const RetroGame* game : games)
            request.gameIds.push_back(game->Id());
        command += games.size() == 1 ? std::format(" ({})", games.front()->Name()) : std::format(" ({} games)", games.size());
    }
    else if (const RetroSystem* system = TargetSystem())
    {
        request.scope = ScrapeScope::System;
        request.systemId = SystemIdOf(*system);
        command += std::format(" ({})", SystemIdOf(*system));
    }
    else
    {
        request.scope = ScrapeScope::Project;
        command += " (project)";
    }
    BeginReevaluate(std::move(request), std::move(command));
}

void RetroScrapeCommands::VerifyMediaCache()
{
    if (!CanVerifyMediaCache())
        return;
    const std::string command = "Verify Media Cache";
    GDDocument* document = m_editor.Documents().Current();
    const auto root = ScrapeServices::ResolveCacheRoot(*document);
    if (!root)
    {
        Fail(command, root.error().ToString());
        return;
    }
    // The count in the question: the file is read here, on the main thread (it is read again by the run, under the lock).
    std::size_t records = 0;
    {
        MediaCacheStore cache(*root);
        if (const auto loaded = cache.Load(); loaded)
            records = cache.Records().size();
        else
        {
            Fail(command, "The media cache cannot be read: " + loaded.error().ToString());
            return;
        }
    }
    m_stage = Stage::Message;
    m_command = command;
    m_verifyQuestion = m_editor.Application().AddWindow(
        std::make_unique<GDEMessageDialog>(m_editor.MainWindow(), command, GDEMessageIcon::Warning, MediaMaintenanceText::VerifyQuestion(records), GDESize{560.0f, 300.0f}));
    m_verifyQuestion->AddButton("Verify", GDEDialogResult::Yes, true);
    m_verifyQuestion->AddButton("Cancel", GDEDialogResult::Cancel);
    m_verifyClosed = m_verifyQuestion->Closed.Connect(this, &RetroScrapeCommands::OnVerifyAnswered);
    m_verifyQuestion->Open();
}

void RetroScrapeCommands::OnVerifyAnswered(GDEDialogResult result)
{
    m_verifyQuestion = nullptr;
    m_stage = Stage::Idle;
    if (result != GDEDialogResult::Yes)
        return;
    StartVerify();
}

void RetroScrapeCommands::StartVerify()
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr || !CanVerifyMediaCache())
        return;
    const std::string command = "Verify Media Cache";
    const auto root = ScrapeServices::ResolveCacheRoot(*document);
    if (!root)
    {
        Fail(command, root.error().ToString());
        return;
    }
    auto job = std::make_unique<MediaCacheVerifyJob>(m_editor.Application(), *root, RetroSystemTableService::Table(), command);
    RetroRunnerJob* raw = job.get();
    m_stage = Stage::Running;
    m_kind = Kind::Verify;
    m_command = command;
    m_document = document;
    if (!m_services.Jobs().StartJob(std::move(job), ProgressDialogWidth))
    {
        m_stage = Stage::Idle;
        m_kind = Kind::None;
        return;
    }
    m_job = raw;
}

void RetroScrapeCommands::ShowAccountDialog()
{
    if (!CanShowAccountDialog())
        return;
    m_stage = Stage::Account;
    m_account = m_editor.Application().AddWindow(std::make_unique<RetroScreenScraperAccountDialog>(m_editor.MainWindow(), Environment()));
    m_accountClosed = m_account->Closed.Connect(this, &RetroScrapeCommands::OnAccountClosed);
    m_account->Open();
}

void RetroScrapeCommands::OnAccountClosed(GDEDialogResult result)
{
    (void)result;
    m_account = nullptr;
    m_stage = Stage::Idle;
}

void RetroScrapeCommands::DownloadLaunchBoxData()
{
    if (!CanDownloadLaunchBoxData())
        return;
    const std::string command = "Download LaunchBox Data";
    GDDocument* document = m_editor.Documents().Current();
    const auto root = ScrapeServices::ResolveCacheRoot(*document);
    std::error_code ec;
    if (!root)
    {
        Fail(command, root.error().ToString());
        return;
    }
    if (!std::filesystem::is_directory(*root, ec))
    {
        Fail(command, Error("The scrape cache folder does not exist", *root).ToString());
        return;
    }
    const ScrapeEnvironment& environment = Environment();
    auto job = std::make_unique<LaunchBoxDownloadJob>(m_editor.Application(), environment.http, LaunchBoxFiles::FolderOf(*root), command);
    RetroRunnerJob* raw = job.get();
    m_stage = Stage::Running;
    m_kind = Kind::LaunchBox;
    m_command = command;
    m_document = document;
    if (!m_services.Jobs().StartJob(std::move(job), ProgressDialogWidth))
    {
        m_stage = Stage::Idle;
        m_kind = Kind::None;
        return;
    }
    m_job = raw;
}

// --- the flows -----------------------------------------------------------------------------

void RetroScrapeCommands::Fail(const std::string& command, const std::string& text)
{
    Log::Error() << command << ": " << text;
    m_lastLog = command + ": " + text;
    m_lastStatus = m_lastLog;
    m_stage = Stage::Message;
    m_kind = Kind::None;
    m_message = m_editor.Application().AddWindow(std::make_unique<GDEMessageDialog>(m_editor.MainWindow(), command, GDEMessageIcon::Error, text));
    m_message->AddButton("Close", GDEDialogResult::Close, true);
    m_messageClosed = m_message->Closed.Connect(this, &RetroScrapeCommands::OnMessageClosed);
    m_message->Open();
}

void RetroScrapeCommands::OnMessageClosed(GDEDialogResult result)
{
    (void)result;
    m_message = nullptr;
    m_stage = Stage::Idle;
}

void RetroScrapeCommands::Report(const std::string& text, const std::string& status)
{
    RetroJobLog::WriteSummary(text);
    m_lastLog = text;
    m_lastStatus = status;
    m_editor.ShowStatusMessage(status);
}

std::string RetroScrapeCommands::GeneratedText()
{
    return std::format("{:%FT%TZ}", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
}

void RetroScrapeCommands::BeginScrape(ScrapeScopeRequest request, std::string command)
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr || !RetroSystemTableService::HasTable())
        return;
    const ScrapeEnvironment& environment = Environment();
    ScrapeServices::Options options;
    options.developerCredentials = environment.developerCredentials;
    // The local part only (no request is made on the main thread): the stores, the names the cache holds and the LaunchBox index.
    auto created = ScrapeServices::Create(*document, RetroSystemTableService::Table(), *environment.http, environment.loginStore.get(), *environment.clock, nullptr, options);
    if (!created)
    {
        Fail(command, created.error().ToString());
        return;
    }
    std::shared_ptr<ScrapeServices> services(std::move(*created));
    auto snapshot = ScrapeSnapshotBuilder::Build(*document, request, RetroSystemTableService::Table(), ScrapeSnapshotBuilder::Purpose::Scrape, &services->CacheNames());
    if (!snapshot)
    {
        Fail(command, snapshot.error().ToString());
        return;
    }
    if (snapshot->IsEmpty())
    {
        std::string text = std::format("{}: nothing to scrape: {} image(s) are already in the project", command, snapshot->slotsSatisfied);
        if (snapshot->slotsLocked != 0)
            text += std::format(", {} are locked", snapshot->slotsLocked);
        if (snapshot->slotsOwnFile != 0)
            text += std::format(", {} use your own file", snapshot->slotsOwnFile);
        if (snapshot->gamesInScope == 0)
            text += "; no game is in scope (only included games are scraped, except with Scrape Game)";
        for (const std::string& note : snapshot->notes)
            text += "\n  note: " + note;
        Report(text, text.substr(0, text.find('\n')));
        ++m_runCount;
        return;
    }
    auto shared = std::make_shared<const ScrapeSnapshot>(std::move(*snapshot));
    auto job = std::make_unique<ScrapeRunJob>(m_editor.Application(), std::move(services), shared, environment.engine, command);
    RetroRunnerJob* raw = job.get();
    m_stage = Stage::Running;
    m_kind = Kind::Scrape;
    m_command = command;
    m_document = document;
    if (!m_services.Jobs().StartJob(std::move(job), ProgressDialogWidth))
    {
        m_stage = Stage::Idle;
        m_kind = Kind::None;
        return;
    }
    m_job = raw;
}

void RetroScrapeCommands::BeginFill(ScrapeScopeRequest request, std::string command, bool refreshOlder)
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr || !RetroSystemTableService::HasTable())
        return;
    const ScrapeEnvironment& environment = Environment();
    ScrapeServices::Options options;
    options.developerCredentials = environment.developerCredentials;
    auto created = ScrapeServices::Create(*document, RetroSystemTableService::Table(), *environment.http, environment.loginStore.get(), *environment.clock, nullptr, options);
    if (!created)
    {
        Fail(command, created.error().ToString());
        return;
    }
    std::shared_ptr<ScrapeServices> services(std::move(*created));
    auto snapshot = ScrapeSnapshotBuilder::Build(*document, request, RetroSystemTableService::Table(), ScrapeSnapshotBuilder::Purpose::CacheFill, &services->CacheNames());
    if (!snapshot)
    {
        Fail(command, snapshot.error().ToString());
        return;
    }
    if (snapshot->GameCount() == 0)
    {
        const std::string text = std::format("{}: nothing to do: no included game is in scope", command);
        Report(text, text);
        ++m_runCount;
        return;
    }
    // The options that exist in the project's configuration: the number of days after which an entry counts as old. Fill ScreenScraper Cache fills
    // what is missing; Update ScreenScraper Cache also asks again about the entries older than that.
    ScreenScraperCacheFillOptions fillOptions;
    fillOptions.engine = environment.engine;
    fillOptions.refreshOlder = refreshOlder;
    if (const ScraperConfig* config = FindScraperConfig(*document))
        fillOptions.refreshDays = config->ScreenScraperCacheRefreshDays();
    auto shared = std::make_shared<const ScrapeSnapshot>(std::move(*snapshot));
    auto job = std::make_unique<ScreenScraperCacheFillJob>(m_editor.Application(), std::move(services), shared, fillOptions, command);
    RetroRunnerJob* raw = job.get();
    m_stage = Stage::Running;
    m_kind = Kind::Fill;
    m_command = command;
    m_document = document;
    if (!m_services.Jobs().StartJob(std::move(job), ProgressDialogWidth))
    {
        m_stage = Stage::Idle;
        m_kind = Kind::None;
        return;
    }
    m_job = raw;
}

void RetroScrapeCommands::BeginReevaluate(ScrapeScopeRequest request, std::string command)
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr || !RetroSystemTableService::HasTable())
        return;
    const ScrapeEnvironment& environment = Environment();
    ScrapeServices::Options options;
    options.developerCredentials = environment.developerCredentials;
    auto created = ScrapeServices::Create(*document, RetroSystemTableService::Table(), *environment.http, environment.loginStore.get(), *environment.clock, nullptr, options);
    if (!created)
    {
        Fail(command, created.error().ToString());
        return;
    }
    std::shared_ptr<ScrapeServices> services(std::move(*created));
    auto snapshot = ReevaluateBestMatches::MakeSnapshot(*document, RetroSystemTableService::Table(), request);
    if (!snapshot)
    {
        Fail(command, snapshot.error().ToString());
        return;
    }
    if (snapshot->IsEmpty())
    {
        std::string text = std::format("{}: nothing to re-evaluate: no unlocked slot with an image uses a dimension search or was filled by a fallback", command);
        if (snapshot->slotsLocked != 0)
            text += std::format("; {} locked {} not touched", snapshot->slotsLocked, snapshot->slotsLocked == 1 ? "slot was" : "slots were");
        if (snapshot->gamesInScope == 0)
            text += "; no game is in scope (only included games are looked at, except for selected games)";
        Report(text, text.substr(0, text.find(';')));
        ++m_runCount;
        return;
    }
    auto shared = std::make_shared<const ScrapeSnapshot>(std::move(*snapshot));
    auto job = std::make_unique<ScrapeRunJob>(m_editor.Application(), std::move(services), shared, environment.engine, command, ScrapeRunTask::Kind::Reevaluate);
    RetroRunnerJob* raw = job.get();
    m_stage = Stage::Running;
    m_kind = Kind::Reevaluate;
    m_command = command;
    m_document = document;
    if (!m_services.Jobs().StartJob(std::move(job), ProgressDialogWidth))
    {
        m_stage = Stage::Idle;
        m_kind = Kind::None;
        return;
    }
    m_job = raw;
}

void RetroScrapeCommands::BeginMetadata(ScrapeScopeRequest request, std::string command)
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr || !RetroSystemTableService::HasTable())
        return;
    const ScrapeEnvironment& environment = Environment();
    ScrapeServices::Options options;
    options.developerCredentials = environment.developerCredentials;
    // The local part only (no request is made on the main thread). ScreenScraper is connected on the worker; without an account the run works from LaunchBox and the
    // answers that are stored already.
    auto created = ScrapeServices::Create(*document, RetroSystemTableService::Table(), *environment.http, environment.loginStore.get(), *environment.clock, nullptr, options);
    if (!created)
    {
        Fail(command, created.error().ToString());
        return;
    }
    std::shared_ptr<ScrapeServices> services(std::move(*created));
    auto snapshot = MetadataSnapshotBuilder::Build(*document, request, RetroSystemTableService::Table(), &services->CacheNames());
    if (!snapshot)
    {
        Fail(command, snapshot.error().ToString());
        return;
    }
    if (snapshot->GameCount() == 0)
    {
        std::string text = std::format("{}: nothing to do: no game is in scope (only included games are scraped, except with Scrape Game Metadata)", command);
        for (const std::string& note : snapshot->scrape.notes)
            text += "\n  note: " + note;
        Report(text, text.substr(0, text.find('\n')));
        ++m_runCount;
        return;
    }
    MetadataRunOptions runOptions;
    runOptions.engine = environment.engine;
    auto shared = std::make_shared<const MetadataSnapshot>(std::move(*snapshot));
    auto job = std::make_unique<MetadataRunJob>(m_editor.Application(), std::move(services), shared, runOptions, command);
    RetroRunnerJob* raw = job.get();
    m_stage = Stage::Running;
    m_kind = Kind::Metadata;
    m_command = command;
    m_document = document;
    if (!m_services.Jobs().StartJob(std::move(job), ProgressDialogWidth))
    {
        m_stage = Stage::Idle;
        m_kind = Kind::None;
        return;
    }
    m_job = raw;
}

void RetroScrapeCommands::FinishMetadata(RetroRunnerJob& job, bool cancelled)
{
    auto& run = static_cast<MetadataRunJob&>(job);
    GDDocument* document = m_editor.Documents().Current();
    m_lastMetadata = MetadataReport();
    if (!run.HasResult())
    {
        if (cancelled)
            Report(m_command + ": cancelled before it ran; nothing was changed", m_command + ": cancelled");
        else
            Fail(m_command, run.Error());
        return;
    }
    // One undo step for everything the run found (also after a cancel: the games looked at so far get their text, the others are left as they are).
    auto applied = MetadataApplier::Apply(*document, m_editor.Stack(), run.Result());
    if (!applied)
    {
        Fail(m_command, "the text could not be applied to the project: " + applied.error().ToString());
        return;
    }
    m_lastMetadata = *applied;
    std::string text = MetadataReportText::Format(*applied);
    if (text.ends_with('\n'))
        text.pop_back();
    if (applied->changed)
        text += "\n  (one undo step)";
    Report(text, MetadataReportText::Summary(*applied));
}

void RetroScrapeCommands::FinishReevaluate(RetroRunnerJob& job, bool cancelled)
{
    auto& run = static_cast<ScrapeRunJob&>(job);
    GDDocument* document = m_editor.Documents().Current();
    if (!run.HasResult())
    {
        if (cancelled)
            Report(m_command + ": cancelled before it ran; nothing was changed", m_command + ": cancelled");
        else
            Fail(m_command, run.Error());
        return;
    }
    const ScrapeRunResult& result = run.Result();
    m_lastScrape = result;
    m_lastApply = ScrapeApplyReport();
    // One undo step for the replacements (none when every pick stays; also after a cancel: what was decided is in the cache).
    std::string applyError;
    auto applied = ReevaluateBestMatches::Apply(*document, m_editor.Stack(), result);
    if (applied)
        m_lastApply = *applied;
    else
        applyError = applied.error().ToString();
    const ReevaluateSummary summary = MediaMaintenanceText::Summarize(result, run.Snapshot());
    std::string text = MediaMaintenanceText::Reevaluate(m_command, result, summary, applied ? &m_lastApply : nullptr);
    if (!applyError.empty())
        text += "\n  failed: the results could not be applied to the project: " + applyError;
    Report(text, MediaMaintenanceText::ReevaluateStatus(m_command, summary, result.cancelled));
}

void RetroScrapeCommands::FinishVerify(RetroRunnerJob& job, bool cancelled)
{
    auto& run = static_cast<MediaCacheVerifyJob&>(job);
    GDDocument* document = m_editor.Documents().Current();
    m_lastVerify = VerifyResult();
    m_lastDangling.clear();
    if (!run.HasResult())
    {
        if (cancelled)
            Report(m_command + ": cancelled before it ran; nothing was removed", m_command + ": cancelled");
        else
            Fail(m_command, run.Error());
        return;
    }
    m_lastVerify = run.Result();
    if (!m_lastVerify.cancelled)
        m_lastDangling = MediaCacheVerifier::FindNodesWithMissingFiles(*document);
    Report(MediaMaintenanceText::Verify(m_command, m_lastVerify, m_lastDangling), MediaMaintenanceText::VerifyStatus(m_command, m_lastVerify));
}

void RetroScrapeCommands::OnJobAbandoned(RetroRunnerJob& job)
{
    if (&job != m_job)
        return;
    m_job = nullptr;
    m_stage = Stage::Idle;
    m_kind = Kind::None;
    m_document = nullptr;
}

void RetroScrapeCommands::OnJobEnded(RetroRunnerJob& job, bool cancelled)
{
    if (&job != m_job)
        return;
    m_job = nullptr;
    m_stage = Stage::Idle;
    const Kind kind = m_kind;
    m_kind = Kind::None;
    // A project that was closed or replaced meanwhile is not the one the run belongs to (the files are in the cache all the same).
    if (m_editor.Documents().Current() == nullptr || m_editor.Documents().Current() != m_document)
    {
        Log::Warning() << m_command << ": the project was closed before the run ended, so nothing was applied";
        m_document = nullptr;
        CacheChanged.Emit();
        return;
    }
    switch (kind)
    {
    case Kind::Scrape:
        FinishScrape(job, cancelled);
        break;
    case Kind::Fill:
        FinishFill(job, cancelled);
        break;
    case Kind::LaunchBox:
        FinishLaunchBox(job, cancelled);
        break;
    case Kind::Reevaluate:
        FinishReevaluate(job, cancelled);
        break;
    case Kind::Verify:
        FinishVerify(job, cancelled);
        break;
    case Kind::Metadata:
        FinishMetadata(job, cancelled);
        break;
    case Kind::None:
        break;
    }
    m_document = nullptr;
    ++m_runCount;
    CacheChanged.Emit();
}

void RetroScrapeCommands::FinishScrape(RetroRunnerJob& job, bool cancelled)
{
    auto& run = static_cast<ScrapeRunJob&>(job);
    GDDocument* document = m_editor.Documents().Current();
    if (!run.HasResult())
    {
        if (cancelled)
            Report(m_command + ": cancelled before it ran; nothing was changed", m_command + ": cancelled");
        else
            Fail(m_command, run.Error());
        return;
    }
    const ScrapeRunResult& result = run.Result();
    m_lastScrape = result;
    m_lastApply = ScrapeApplyReport();
    // One undo step for everything the run found (also after a cancel: the files are in the cache, so the project gets what the cache has).
    std::string applyError;
    const std::string undoText = std::format("{}: {} image(s)", m_command, ScrapeLogText::ImageCount(result));
    auto applied = ScrapeResultApplier::Apply(*document, m_editor.Stack(), result, undoText);
    if (applied)
        m_lastApply = *applied;
    else
        applyError = applied.error().ToString();
    // The report file, beside the project file.
    std::string writeError;
    m_lastReportFile.clear();
    const auto written = ScrapeReport::Write(document->Path().parent_path(), ScrapeReport::Text(result, document->Path().stem().generic_string(), GeneratedText()));
    if (written)
        m_lastReportFile = written->generic_string();
    else
        writeError = written.error().ToString();
    std::string text = ScrapeLogText::Scrape(m_command, result, applied ? &m_lastApply : nullptr, std::filesystem::path(m_lastReportFile).filename().generic_string());
    if (!applyError.empty())
        text += "\n  failed: the results could not be applied to the project: " + applyError;
    if (!writeError.empty())
        text += "\n  failed: the report could not be written: " + writeError;
    if (const std::string hint = ScrapeLogText::PixelcadeReviewHint(result); !hint.empty())
        text += "\n  " + hint;
    Report(text, ScrapeLogText::StatusLine(m_command, result));
}

void RetroScrapeCommands::FinishFill(RetroRunnerJob& job, bool cancelled)
{
    auto& run = static_cast<ScreenScraperCacheFillJob&>(job);
    GDDocument* document = m_editor.Documents().Current();
    if (!run.HasResult())
    {
        if (cancelled)
            Report(m_command + ": cancelled before it ran; nothing was changed", m_command + ": cancelled");
        else
            Fail(m_command, run.Error());
        return;
    }
    const ScreenScraperCacheFillResult& result = run.Result();
    m_lastFill = result;
    m_lastApply = ScrapeApplyReport();
    // The ScreenScraper game ids the answers taught, in one undo step.
    std::string applyError;
    auto applied = ScrapeResultApplier::Apply(*document, m_editor.Stack(), result.ToRunResult(),
                                              std::format("{}: {} game id(s)", m_command, result.learnedIds.size()));
    if (applied)
        m_lastApply = *applied;
    else
        applyError = applied.error().ToString();
    // The report file, only when there are games to name in it: else the last scrape's report stays.
    m_lastReportFile.clear();
    std::string reportFile;
    std::string writeError;
    if (!result.notGames.empty())
    {
        const auto written = ScrapeReport::Write(document->Path().parent_path(), ScrapeReport::FillText(result, document->Path().stem().generic_string(), GeneratedText()));
        if (written)
        {
            m_lastReportFile = written->generic_string();
            reportFile = written->filename().generic_string();
        }
        else
            writeError = written.error().ToString();
    }
    std::string text = ScrapeLogText::Fill(m_command, result, applied ? &m_lastApply : nullptr, reportFile);
    if (!applyError.empty())
        text += "\n  failed: the game ids could not be applied to the project: " + applyError;
    if (!writeError.empty())
        text += "\n  failed: the report could not be written: " + writeError;
    Report(text, ScrapeLogText::FillStatusLine(m_command, result));
}

void RetroScrapeCommands::FinishLaunchBox(RetroRunnerJob& job, bool cancelled)
{
    auto& download = static_cast<LaunchBoxDownloadJob&>(job);
    m_lastLaunchBoxDownloaded = download.Downloaded();
    m_lastLaunchBoxIndexed = download.Indexed();
    std::string text;
    if (download.Downloaded() && download.Indexed())
    {
        text = std::format("{}: done: the data was downloaded ({} bytes) and unpacked, and its index was built", m_command, download.ZipBytes());
        if (!download.IndexSaveProblem().empty())
            text += "\n  note: the index could not be saved (it is built again when needed): " + download.IndexSaveProblem();
        Report(text, m_command + ": done");
        return;
    }
    if (download.Downloaded())
    {
        text = std::format("{}: the data was downloaded and unpacked, but its index could not be built: {}", m_command, download.Error());
        Report(text + "\n  failed: " + download.Error(), text);
        return;
    }
    if (cancelled || download.Error() == "cancelled")
    {
        text = m_command + ": cancelled; the LaunchBox data that was there before is unchanged";
        Report(text, text);
        return;
    }
    text = m_command + ": failed; the LaunchBox data that was there before is unchanged";
    Report(text + "\n  failed: " + download.Error(), text);
}

} // namespace RetroManager