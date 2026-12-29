#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Scraper/Media/MediaCacheVerifier.h"
#include "Scraper/Metadata/MetadataReport.h"
#include "Scraper/Scrape/ScrapeEnvironment.h"
#include "Scraper/Scrape/ScrapeResult.h"
#include "Scraper/Scrape/ScrapeResultApplier.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"
#include "Scraper/Scrape/ScreenScraperCacheFill.h"
#include "Signals.h"
#include "UniqueId.h"

namespace GenericData
{
class GDDocument;
class GDEEditorApplication;
class GDEMenuModel;
class GDEMessageDialog;
enum class GDEDialogResult;
} // namespace GenericData

namespace RetroManager
{

class RetroBulkClassifyDialog;
class RetroPixelcadeReviewDialog;
class RetroRunnerJob;
class RetroScreenScraperAccountDialog;
class RetroServiceCommands;
class RetroSystem;
class RetroGame;

// The scraping commands: the "Scrape" submenu of the Collection menu and the context entries of the project tree.
//
//   Scrape Project           every included game of the project (the slots of the scraper configuration that are not filled yet)
//   Scrape System            the selected system (or the system of the selected game), included games only
//   Scrape Game              the selected game or games, included or not
//   Scrape System Images     the images of the selected system itself (its logo ...); without a selected system, of every system
//   Scrape Project / System / Game Metadata  the text of the games (description, dates, people, genre, players, rating; the name only when the project says so)
//                            from ScreenScraper and LaunchBox, in the scope of the matching image command; one undo step, a report in the Output panel
//   Forget User Edits        the selected games' text fields that the user typed (origin User) go back to the scrape: the values stay, the next Scrape Metadata may replace them
//   Fill ScreenScraper Cache one ScreenScraper lookup for every included game that is not in the cache yet (a project, or the selected system)
//   Download LaunchBox Data  downloads Metadata.zip, unpacks it and builds the index; the old data is replaced only after a complete download
//   Update ScreenScraper Cache  the same, and also asks again about the games whose cached answer is older than the configuration's number of days
//   Bulk Classify...         one slot of every included game of the selected system(s) (or of the selected games), page by page (RetroBulkClassifyDialog)
//   Review Pixelcade Matches... the questionable matches of the Pixelcade marquee folder, page by page, accept or skip them (RetroPixelcadeReviewDialog)
//   Re-evaluate Best Matches ranks the pictures of the slots that use a dimension search again, and retries the slots a fallback filled (one undo step)
//   Verify Media Cache       removes the cache records whose file is gone (never a file), after a question; reports what the project points at that is gone
//   ScreenScraper Account... the dialog: user name, password, Test, Save, Remove
//
// All but the account dialog are disabled while a job runs, without a project and when the project has no scrape cache folder. The flow of
// a scrape: the local part of the services and the snapshot are made on the main thread (no network); the run (ScreenScraper is connected
// first) goes on a worker under the progress dialog; when it ends the results are applied through the command stack as ONE undo step, the
// report goes to the Output panel (the summary and the failures first, capped) and to ScrapeReport.txt in the project folder, and the status
// bar shows the summary. Cancel keeps what the run found: the files are in the cache already, so the results received so far are applied
// (the project then holds exactly what the cache holds), and the report says the run was cancelled.
//
// The network, the login store and the clock come from a ScrapeEnvironment: the real one is made at the first use; tests give theirs
// first (SetEnvironment) and never touch the real services.
class RetroScrapeCommands : public GenericData::SignalReceiver
{
public:
    static constexpr std::string_view ScrapeProjectId = "Retro.ScrapeProject";
    static constexpr std::string_view ScrapeSystemId = "Retro.ScrapeSystem";
    static constexpr std::string_view ScrapeGameId = "Retro.ScrapeGame";
    static constexpr std::string_view ScrapeSystemImagesId = "Retro.ScrapeSystemImages";
    static constexpr std::string_view FillScreenScraperCacheId = "Retro.FillScreenScraperCache";
    static constexpr std::string_view DownloadLaunchBoxDataId = "Retro.DownloadLaunchBoxData";
    static constexpr std::string_view ScreenScraperAccountId = "Retro.ScreenScraperAccount";
    static constexpr std::string_view UpdateScreenScraperCacheId = "Retro.UpdateScreenScraperCache";
    static constexpr std::string_view ScrapeMetadataProjectId = "Retro.ScrapeMetadataProject";
    static constexpr std::string_view ScrapeMetadataSystemId = "Retro.ScrapeMetadataSystem";
    static constexpr std::string_view ScrapeMetadataGameId = "Retro.ScrapeMetadataGame";
    static constexpr std::string_view ForgetUserEditsId = "Retro.ForgetUserEdits";
    static constexpr std::string_view BulkClassifyId = "Retro.BulkClassify";
    static constexpr std::string_view ReevaluateBestMatchesId = "Retro.ReevaluateBestMatches";
    static constexpr std::string_view VerifyMediaCacheId = "Retro.VerifyMediaCache";
    static constexpr std::string_view ReviewPixelcadeMatchesId = "Retro.ReviewPixelcadeMatches";
    static constexpr std::string_view MenuTitle = "Scra&pe";
    static constexpr std::string_view SystemsClassName = "RetroSystems";
    static constexpr std::string_view SystemClassName = "RetroSystem";
    static constexpr std::string_view GameClassName = "RetroGame";
    // The width of the progress dialog of the scraping jobs (their status line is long).
    static constexpr float ProgressDialogWidth = 760.0f;

    // Registers the commands and the project tree's context entries.
    RetroScrapeCommands(GenericData::GDEEditorApplication& editor, RetroServiceCommands& services);
    ~RetroScrapeCommands() override;
    RetroScrapeCommands(const RetroScrapeCommands&) = delete;
    RetroScrapeCommands& operator=(const RetroScrapeCommands&) = delete;

    // The "Scrape" submenu, added to the Collection menu.
    void BuildMenu(GenericData::GDEMenuModel& model) const;

    // What the commands reach the outside through. Give the tests' environment before the first command; without one the real environment is
    // made the first time a command needs it.
    void SetEnvironment(ScrapeEnvironment environment);
    [[nodiscard]] const ScrapeEnvironment& Environment();

    void ScrapeProject();
    void ScrapeSystem();
    void ScrapeGame();
    // Scrape Game for one game that need not be the selected one (the Media panel's "Scrape Game": the panel can show a game whose scraped node is
    // what is selected). The same rules and the same job as the command.
    void ScrapeGameOf(const RetroGame& game);
    void ScrapeSystemImages();
    // Scrape Metadata: the text of the games of the project (included games), of the selected system, or of the selected games. A cancelled run applies what it
    // had found (the report says so), as a scrape does.
    void ScrapeMetadataProject();
    void ScrapeMetadataSystem();
    void ScrapeMetadataGame();
    // Removes the origin User of the text fields of the selected games, in one undo step; the values stay.
    void ForgetUserEdits();
    void FillScreenScraperCache();
    void DownloadLaunchBoxData();
    // The same as Fill ScreenScraper Cache with `refreshOlder` on.
    void UpdateScreenScraperCache();
    // Opens the Bulk Classify dialog for the selected systems or games (nothing while it is open or a job runs).
    void BulkClassify();
    // Opens the Review Pixelcade Matches dialog for the selected games, the selected system or the project (nothing while it is open or a job runs).
    void ReviewPixelcadeMatches();
    void ReevaluateBestMatches();
    // Asks first (the question is `VerifyDialog()`); Yes verifies on a worker under the progress dialog.
    void VerifyMediaCache();
    // Opens the account dialog (nothing while it is open or a job runs).
    void ShowAccountDialog();

    [[nodiscard]] bool CanScrapeProject() const;
    [[nodiscard]] bool CanScrapeSystem() const;
    [[nodiscard]] bool CanScrapeGame() const;
    // A project with a scrape cache folder is open and nothing runs.
    [[nodiscard]] bool CanScrapeGameOf() const { return CanRun(); }
    [[nodiscard]] bool CanScrapeSystemImages() const;
    [[nodiscard]] bool CanScrapeMetadataProject() const { return CanRun(); }
    [[nodiscard]] bool CanScrapeMetadataSystem() const;
    [[nodiscard]] bool CanScrapeMetadataGame() const;
    // A project is open, nothing runs, and a selected game has a text field the user typed.
    [[nodiscard]] bool CanForgetUserEdits() const;
    [[nodiscard]] bool CanFillScreenScraperCache() const;
    [[nodiscard]] bool CanDownloadLaunchBoxData() const;
    [[nodiscard]] bool CanUpdateScreenScraperCache() const;
    [[nodiscard]] bool CanBulkClassify() const;
    [[nodiscard]] bool CanReviewPixelcadeMatches() const;
    [[nodiscard]] bool CanReevaluateBestMatches() const;
    [[nodiscard]] bool CanVerifyMediaCache() const;
    [[nodiscard]] bool CanShowAccountDialog() const;

    // True from the start of a command until its flow has ended (a dialog is open, a job runs, or an outside run holds the scrape cache).
    [[nodiscard]] bool IsBusy() const { return m_stage != Stage::Idle; }
    // Something that is not a command but works on the scrape cache in the background (the Alternatives dialog's fetch) reserves the cache here
    // first: true when it may go on, false when a command, a job or another reservation is there already. While reserved IsBusy is true and every
    // command is disabled, so no scrape starts on top of it. EndExternalRun gives the reservation back (a call without a reservation does nothing).
    [[nodiscard]] bool BeginExternalRun();
    void EndExternalRun();
    [[nodiscard]] bool HasExternalRun() const { return m_stage == Stage::External; }
    // A run that may have added files or records to the scrape cache has ended (a scrape, a cache fill, the LaunchBox download, an outside run):
    // what a view read from the cache is out of date. Emitted after the results were applied to the project.
    GenericData::Signal<> CacheChanged;
    [[nodiscard]] RetroScreenScraperAccountDialog* AccountDialog() const { return m_account; }
    [[nodiscard]] GenericData::GDEMessageDialog* MessageDialog() const { return m_message; }
    // The question of Verify Media Cache while it is open, and the Bulk Classify dialog while it is open.
    [[nodiscard]] GenericData::GDEMessageDialog* VerifyDialog() const { return m_verifyQuestion; }
    [[nodiscard]] RetroBulkClassifyDialog* BulkDialog() const { return m_bulk; }
    [[nodiscard]] RetroPixelcadeReviewDialog* ReviewDialog() const { return m_review; }

    // What the last command of each kind did.
    [[nodiscard]] const ScrapeRunResult& LastScrape() const { return m_lastScrape; }
    [[nodiscard]] const ScrapeApplyReport& LastApply() const { return m_lastApply; }
    [[nodiscard]] const ScreenScraperCacheFillResult& LastFill() const { return m_lastFill; }
    [[nodiscard]] const MetadataReport& LastMetadata() const { return m_lastMetadata; }
    [[nodiscard]] const VerifyResult& LastVerify() const { return m_lastVerify; }
    // The nodes that pointed at a missing file after the last verification.
    [[nodiscard]] const std::vector<MissingNode>& LastDangling() const { return m_lastDangling; }
    // The text last written to the Output panel by a command, and the path of the last report file ("" when none was written).
    [[nodiscard]] const std::string& LastLogText() const { return m_lastLog; }
    [[nodiscard]] const std::string& LastReportFile() const { return m_lastReportFile; }
    // The status bar text of the last command.
    [[nodiscard]] const std::string& LastStatus() const { return m_lastStatus; }
    // The LaunchBox download: whether the files are in place, whether the index was built, and why not.
    [[nodiscard]] bool LastLaunchBoxDownloaded() const { return m_lastLaunchBoxDownloaded; }
    [[nodiscard]] bool LastLaunchBoxIndexed() const { return m_lastLaunchBoxIndexed; }
    // How many commands have run to their end (tests wait for it).
    [[nodiscard]] std::size_t RunCount() const { return m_runCount; }

private:
    enum class Stage
    {
        Idle,
        Message,
        Running,
        Account,
        External
    };
    enum class Kind
    {
        None,
        Scrape,
        Fill,
        LaunchBox,
        Reevaluate,
        Verify,
        Metadata
    };

    void Register(GenericData::GDEEditorApplication& editor, std::string_view id, const char* label, const char* description, void (RetroScrapeCommands::*run)(),
                  bool (RetroScrapeCommands::*can)() const);
    // A project is open, the system table is loaded, no job runs, no question is open, and the project has a scrape cache folder.
    [[nodiscard]] bool CanRun() const;
    [[nodiscard]] bool HasCacheFolder() const;
    // The selected system, or the system of the selected game, or null.
    [[nodiscard]] RetroSystem* TargetSystem() const;
    [[nodiscard]] std::vector<RetroGame*> SelectedGames() const;

    void BeginScrape(ScrapeScopeRequest request, std::string command);
    void BeginFill(ScrapeScopeRequest request, std::string command, bool refreshOlder = false);
    void BeginReevaluate(ScrapeScopeRequest request, std::string command);
    void BeginMetadata(ScrapeScopeRequest request, std::string command);
    void FinishMetadata(RetroRunnerJob& job, bool cancelled);
    void StartVerify();
    void OnVerifyAnswered(GenericData::GDEDialogResult result);
    void OnBulkClosed(GenericData::GDEDialogResult result);
    void OnReviewClosed(GenericData::GDEDialogResult result);
    void FinishReevaluate(RetroRunnerJob& job, bool cancelled);
    void FinishVerify(RetroRunnerJob& job, bool cancelled);
    void Fail(const std::string& command, const std::string& text);
    void OnMessageClosed(GenericData::GDEDialogResult result);
    void OnAccountClosed(GenericData::GDEDialogResult result);
    void OnJobEnded(RetroRunnerJob& job, bool cancelled);
    void OnJobAbandoned(RetroRunnerJob& job);
    void FinishScrape(RetroRunnerJob& job, bool cancelled);
    void FinishFill(RetroRunnerJob& job, bool cancelled);
    void FinishLaunchBox(RetroRunnerJob& job, bool cancelled);
    void Report(const std::string& text, const std::string& status);
    [[nodiscard]] static std::string GeneratedText();

    GenericData::GDEEditorApplication& m_editor;
    RetroServiceCommands& m_services;
    ScrapeEnvironment m_environment;
    bool m_hasEnvironment = false;
    Stage m_stage = Stage::Idle;
    Kind m_kind = Kind::None;
    RetroRunnerJob* m_job = nullptr;
    GenericData::GDDocument* m_document = nullptr;
    std::string m_command;
    ScrapeRunResult m_lastScrape;
    ScrapeApplyReport m_lastApply;
    ScreenScraperCacheFillResult m_lastFill;
    MetadataReport m_lastMetadata;
    VerifyResult m_lastVerify;
    std::vector<MissingNode> m_lastDangling;
    std::string m_lastLog;
    std::string m_lastReportFile;
    std::string m_lastStatus;
    bool m_lastLaunchBoxDownloaded = false;
    bool m_lastLaunchBoxIndexed = false;
    std::size_t m_runCount = 0;
    RetroScreenScraperAccountDialog* m_account = nullptr;
    GenericData::GDEMessageDialog* m_message = nullptr;
    GenericData::GDEMessageDialog* m_verifyQuestion = nullptr;
    RetroBulkClassifyDialog* m_bulk = nullptr;
    RetroPixelcadeReviewDialog* m_review = nullptr;
    GenericData::Connection m_reviewClosed;
    GenericData::Connection m_verifyClosed;
    GenericData::Connection m_bulkClosed;
    GenericData::Connection m_accountClosed;
    GenericData::Connection m_messageClosed;
};

} // namespace RetroManager