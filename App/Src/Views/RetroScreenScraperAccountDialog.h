#pragma once

#include <atomic>
#include <memory>
#include <optional>
#include <string>

#include "Dialogs/GDEDialog.h"
#include "GDLogin.h"
#include "GDTaskGroup.h"
#include "GDWorkerTask.h"
#include "Scraper/Scrape/ScrapeEnvironment.h"
#include "Scraper/ScreenScraper/ScreenScraperUserInfo.h"
#include "Signals.h"

namespace GenericData
{
class GDEButton;
class GDELabel;
class GDETextField;
} // namespace GenericData

namespace RetroManager
{

// The ScreenScraper account: the user name and the password (masked while typed), the buttons Test, Save and Remove, and Close.
//   * Test asks ScreenScraper (ssuserInfos, on a worker thread, never on the main thread) with what is typed, else with the stored login, else
//     anonymously, and shows the account's limits (threads, requests per day and per minute, requests used today) or why it failed.
//   * Save stores the typed login in the login store (on Windows the Credential Manager, under the name the old tool used).
//   * Remove deletes the stored login.
// The dialog says whether this build has developer credentials (never the values) and what is stored (the user name only). The password is
// kept in the password field and in the login that is handed over; it is never written to the log, to a label or to the project, and the field
// is emptied after Save. Asynchronous like every dialog: add it with GDEApplication::AddWindow, connect to Closed and Open.
class RetroScreenScraperAccountDialog : public GenericData::GDEDialog
{
public:
    RetroScreenScraperAccountDialog(GenericData::GDEWindow& parent, ScrapeEnvironment environment);
    ~RetroScreenScraperAccountDialog() override;

    GenericData::GDETextField* UserNameField() const { return m_userName; }
    GenericData::GDETextField* PasswordField() const { return m_password; }
    GenericData::GDEButton* TestButton() const { return m_test; }
    GenericData::GDEButton* SaveButton() const { return m_save; }
    GenericData::GDEButton* RemoveButton() const { return m_remove; }
    GenericData::GDEButton* CloseButton() const { return m_close; }
    // "Developer credentials: built into this program" or the opposite.
    GenericData::GDELabel* DeveloperLabel() const { return m_developer; }
    // "Stored login: user name X" or "No login stored".
    GenericData::GDELabel* StoredLabel() const { return m_stored; }
    // The result of the last Test, Save or Remove (empty before any).
    GenericData::GDELabel* ResultLabel() const { return m_result; }
    // The limits line of a successful Test.
    GenericData::GDELabel* LimitsLabel() const { return m_limits; }

    // True from the press of Test until the answer has arrived.
    bool IsTesting() const { return m_testing; }
    // How many tests have finished (tests wait for it).
    std::size_t TestCount() const { return m_testCount; }
    // The text a test shows for the account's limits.
    static std::string LimitsText(const ScreenScraperUserInfo& info);

    void RunTest();
    void RunSave();
    void RunRemove();

private:
    void OnTestFinished(GenericData::GDWorkerTask& task);
    void ShowStored();
    void SetResult(const std::string& text, bool good);
    void SetBusy(bool busy);
    // The login typed in the fields; no value when both are empty. An empty user name or password alone is a problem the caller reports.
    std::optional<GenericData::GDLogin> TypedLogin() const;

    ScrapeEnvironment m_environment;
    GenericData::GDETextField* m_userName = nullptr;
    GenericData::GDETextField* m_password = nullptr;
    GenericData::GDEButton* m_test = nullptr;
    GenericData::GDEButton* m_save = nullptr;
    GenericData::GDEButton* m_remove = nullptr;
    GenericData::GDEButton* m_close = nullptr;
    GenericData::GDELabel* m_developer = nullptr;
    GenericData::GDELabel* m_stored = nullptr;
    GenericData::GDELabel* m_result = nullptr;
    GenericData::GDELabel* m_limits = nullptr;
    GenericData::GDTaskGroup m_group;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    bool m_testing = false;
    std::size_t m_testCount = 0;
};

} // namespace RetroManager