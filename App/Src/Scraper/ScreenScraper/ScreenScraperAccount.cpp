#include "Scraper/ScreenScraper/ScreenScraperAccount.h"

#include "Scraper/ScreenScraper/ScreenScraperDevCredentials.h"

using GenericData::Error;
using GenericData::GDLogin;

namespace RetroManager
{

std::expected<std::optional<GDLogin>, Error> ScreenScraperAccount::Load(GenericData::GDLoginStore& store)
{
    return store.Get(TargetName);
}

std::expected<void, Error> ScreenScraperAccount::Save(GenericData::GDLoginStore& store, const GDLogin& login)
{
    if (login.userName.empty() || login.password.empty())
        return std::unexpected(Error("a ScreenScraper login needs a user name and a password"));
    return store.Set(TargetName, login);
}

std::expected<void, Error> ScreenScraperAccount::Remove(GenericData::GDLoginStore& store)
{
    return store.Remove(TargetName);
}

ScreenScraperCredentials ScreenScraperAccount::MakeCredentials(const std::optional<GDLogin>& login)
{
    return MakeCredentials(login, ScreenScraperDevCredentials::DevId(), ScreenScraperDevCredentials::DevPassword());
}

ScreenScraperCredentials ScreenScraperAccount::MakeCredentials(const std::optional<GDLogin>& login, const std::string& devId, const std::string& devPassword)
{
    ScreenScraperCredentials credentials;
    credentials.devId = devId;
    credentials.devPassword = devPassword;
    if (login)
    {
        credentials.userName = login->userName;
        credentials.userPassword = login->password;
    }
    return credentials;
}

std::expected<ScreenScraperUserInfo, ScreenScraperFailure> ScreenScraperAccount::Test(const ScreenScraperClient& client, const std::atomic<bool>* cancel)
{
    return client.UserInfo(cancel);
}

} // namespace RetroManager
