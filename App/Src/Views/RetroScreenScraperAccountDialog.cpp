#include "Views/RetroScreenScraperAccountDialog.h"

#include <format>

#include "Application/GDEApplication.h"
#include "GDWorkerPool.h"
#include "Layout/GDEBoxLayout.h"
#include "Log.h"
#include "Scraper/ScreenScraper/ScreenScraperAccount.h"
#include "Scraper/ScreenScraper/ScreenScraperAccountTestTask.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDETextField.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

GDELabel* AddLabel(GDEWidget& body, GDEBoxLayout& column, const std::string& text, const char* colorToken = nullptr)
{
    GDELabel* label = body.AddChild(std::make_unique<GDELabel>(text));
    if (colorToken != nullptr)
        label->SetColorToken(colorToken);
    column.AddWidget(label, 0.0f);
    return label;
}

// A row: a label of fixed width and a field that takes the rest.
GDETextField* AddFieldRow(GDEWidget& body, GDEBoxLayout& column, const std::string& caption, bool password)
{
    auto row = std::make_unique<GDEWidget>("retroScreenScraperAccountRow");
    auto rowLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Horizontal);
    GDEBoxLayout* line = rowLayout.get();
    row->SetLayout(std::move(rowLayout));
    GDELabel* label = row->AddChild(std::make_unique<GDELabel>(caption));
    line->AddWidget(label, 0.0f);
    auto* field = static_cast<GDETextField*>(row->AddChild(std::make_unique<GDETextField>()));
    field->SetPasswordMode(password);
    line->AddWidget(field, 1.0f);
    column.AddWidget(body.AddChild(std::move(row)), 0.0f);
    return field;
}

} // namespace

std::string RetroScreenScraperAccountDialog::LimitsText(const ScreenScraperUserInfo& info)
{
    const std::string perDay = info.maxRequestsPerDay > 0 ? std::format("{}", info.maxRequestsPerDay) : std::string("no limit");
    const std::string perMinute = info.requestsPerMinute > 0 ? std::format("{}", info.requestsPerMinute) : std::string("no limit");
    return std::format("Threads: {}; requests per day: {}; requests per minute: {}; requests used today: {}", info.maxThreads, perDay, perMinute, info.requestsToday);
}

RetroScreenScraperAccountDialog::RetroScreenScraperAccountDialog(GDEWindow& parent, ScrapeEnvironment environment)
    : GDEDialog(parent, "ScreenScraper Account", {760.0f, 360.0f}), m_environment(std::move(environment)), m_cancel(std::make_shared<std::atomic<bool>>(false))
{
    auto body = std::make_unique<GDEWidget>("retroScreenScraperAccountBody");
    auto bodyLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = bodyLayout.get();
    body->SetLayout(std::move(bodyLayout));
    m_developer = AddLabel(*body, *column,
                           m_environment.DeveloperCredentialsAvailable() ? "Developer credentials: built into this program"
                                                                         : "Developer credentials: not built into this program, so ScreenScraper cannot be used",
                           m_environment.DeveloperCredentialsAvailable() ? nullptr : "@TextMuted");
    AddLabel(*body, *column, "The login is kept in Windows Credential Manager, in the entry RetroScraper also uses: Save and Remove change it for both.", "@TextMuted");
    m_stored = AddLabel(*body, *column, "", "@TextMuted");
    m_userName = AddFieldRow(*body, *column, "User name:", false);
    m_password = AddFieldRow(*body, *column, "Password:", true);
    m_result = AddLabel(*body, *column, "");
    m_limits = AddLabel(*body, *column, "", "@TextMuted");
    SetContent(std::move(body));

    m_test = AddButton("Test", GDEDialogResult::None);
    m_save = AddButton("Save", GDEDialogResult::None);
    m_remove = AddButton("Remove", GDEDialogResult::None);
    m_close = AddButton("Close", GDEDialogResult::Close, true);
    m_test->Clicked.Connect(this, &RetroScreenScraperAccountDialog::RunTest);
    m_save->Clicked.Connect(this, &RetroScreenScraperAccountDialog::RunSave);
    m_remove->Clicked.Connect(this, &RetroScreenScraperAccountDialog::RunRemove);
    m_group.TaskFinished.Connect(this, &RetroScreenScraperAccountDialog::OnTestFinished);
    ShowStored();
}

RetroScreenScraperAccountDialog::~RetroScreenScraperAccountDialog()
{
    *m_cancel = true;
    m_group.Cancel();
}

void RetroScreenScraperAccountDialog::ShowStored()
{
    if (m_environment.loginStore == nullptr)
    {
        m_stored->SetText("No place to keep a login is available");
        return;
    }
    const auto stored = ScreenScraperAccount::Load(*m_environment.loginStore);
    if (!stored)
        m_stored->SetText("The stored login could not be read: " + std::string(stored.error().Message()));
    else if (!stored->has_value())
        m_stored->SetText("No login stored: ScreenScraper is used anonymously");
    else
    {
        m_stored->SetText("Stored login: user name " + (*stored)->userName);
        if (m_userName->Text().empty())
            m_userName->SetText((*stored)->userName);
        m_password->SetPlaceholder("(stored)");
    }
}

void RetroScreenScraperAccountDialog::SetResult(const std::string& text, bool good)
{
    m_result->SetText(text);
    m_result->SetColorToken(good ? "@Text" : "@TextMuted");
}

void RetroScreenScraperAccountDialog::SetBusy(bool busy)
{
    m_testing = busy;
    m_test->SetEnabled(!busy);
    m_save->SetEnabled(!busy);
    m_remove->SetEnabled(!busy);
}

std::optional<GDLogin> RetroScreenScraperAccountDialog::TypedLogin() const
{
    if (m_userName->Text().empty() && m_password->Text().empty())
        return std::nullopt;
    GDLogin login;
    login.userName = m_userName->Text();
    login.password = m_password->Text();
    return login;
}

void RetroScreenScraperAccountDialog::RunTest()
{
    if (m_testing)
        return;
    m_limits->SetText("");
    std::optional<GDLogin> login = TypedLogin();
    std::string source;
    if (login.has_value() && (login->userName.empty() || login->password.empty()))
    {
        SetResult("Type both a user name and a password to test them (or leave both empty to test the stored login).", false);
        return;
    }
    if (login.has_value())
        source = "the typed login";
    else if (m_environment.loginStore != nullptr)
    {
        const auto stored = ScreenScraperAccount::Load(*m_environment.loginStore);
        if (stored && stored->has_value())
        {
            login = **stored;
            source = "the stored login";
        }
    }
    if (!login.has_value())
        source = "no login (anonymous)";
    if (!m_environment.DeveloperCredentialsAvailable())
    {
        SetResult("This build has no ScreenScraper developer credentials, so ScreenScraper cannot be asked.", false);
        return;
    }
    const auto [devId, devPassword] = m_environment.DeveloperCredentials();
    SetResult("Testing " + source + "...", true);
    SetBusy(true);
    *m_cancel = false;
    GDEApplication::Instance().Workers().Submit(std::make_unique<ScreenScraperAccountTestTask>(m_environment.http, devId, devPassword, std::move(login), m_cancel), &m_group);
}

void RetroScreenScraperAccountDialog::OnTestFinished(GDWorkerTask& task)
{
    auto& test = static_cast<ScreenScraperAccountTestTask&>(task);
    SetBusy(false);
    ++m_testCount;
    if (task.GetState() == GDWorkerTask::State::Succeeded && test.Succeeded())
    {
        SetResult("The login was accepted.", true);
        m_limits->SetText(LimitsText(test.Info()));
        Log::Info() << "ScreenScraper account test: the login was accepted";
        return;
    }
    const std::string why = task.GetState() == GDWorkerTask::State::Succeeded ? test.Failure()
                            : task.GetState() == GDWorkerTask::State::Failed  ? "the test failed: " + task.FailureMessage()
                                                                              : std::string("the test was cancelled");
    SetResult("The test failed: " + why, false);
    m_limits->SetText("");
    Log::Info() << "ScreenScraper account test failed: " << why;
}

void RetroScreenScraperAccountDialog::RunSave()
{
    if (m_testing)
        return;
    const std::optional<GDLogin> login = TypedLogin();
    if (!login.has_value() || login->userName.empty() || login->password.empty())
    {
        SetResult("Type both a user name and a password to save.", false);
        return;
    }
    if (m_environment.loginStore == nullptr)
    {
        SetResult("No place to keep a login is available.", false);
        return;
    }
    const auto saved = ScreenScraperAccount::Save(*m_environment.loginStore, *login);
    if (!saved)
    {
        SetResult("The login could not be saved: " + std::string(saved.error().Message()), false);
        return;
    }
    m_password->SetText("");
    m_limits->SetText("");
    SetResult("The login was saved.", true);
    Log::Info() << "ScreenScraper account: the login was saved";
    ShowStored();
}

void RetroScreenScraperAccountDialog::RunRemove()
{
    if (m_testing)
        return;
    if (m_environment.loginStore == nullptr)
    {
        SetResult("No place to keep a login is available.", false);
        return;
    }
    const auto removed = ScreenScraperAccount::Remove(*m_environment.loginStore);
    if (!removed)
    {
        SetResult("The login could not be removed: " + std::string(removed.error().Message()), false);
        return;
    }
    m_userName->SetText("");
    m_password->SetText("");
    m_password->SetPlaceholder("");
    m_limits->SetText("");
    SetResult("The stored login was removed.", true);
    Log::Info() << "ScreenScraper account: the stored login was removed";
    ShowStored();
}

} // namespace RetroManager