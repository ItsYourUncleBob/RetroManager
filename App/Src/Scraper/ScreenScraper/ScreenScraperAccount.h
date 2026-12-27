#pragma once

#include <expected>
#include <optional>
#include <string>
#include <string_view>

#include "Error.h"
#include "GDLogin.h"
#include "GDLoginStore.h"
#include "Scraper/ScreenScraper/ScreenScraperClient.h"
#include "Scraper/ScreenScraper/ScreenScraperCredentials.h"
#include "Scraper/ScreenScraper/ScreenScraperFailure.h"
#include "Scraper/ScreenScraper/ScreenScraperUserInfo.h"

namespace RetroManager
{

// The person's ScreenScraper login, kept in the login store (on Windows the Credential Manager) under the name the old RetroScraper used, so
// that its stored login is found. The password is never logged or shown. No instances.
class ScreenScraperAccount
{
public:
    ScreenScraperAccount() = delete;

    static constexpr std::string_view TargetName = "RetroTools_ScreenScraper_User";

    // The stored login, or no value when there is none.
    [[nodiscard]] static std::expected<std::optional<GenericData::GDLogin>, GenericData::Error> Load(GenericData::GDLoginStore& store);
    // Stores the login, replacing the old one. A login without a user name or without a password is an Error.
    [[nodiscard]] static std::expected<void, GenericData::Error> Save(GenericData::GDLoginStore& store, const GenericData::GDLogin& login);
    // Removing when nothing is stored succeeds.
    [[nodiscard]] static std::expected<void, GenericData::Error> Remove(GenericData::GDLoginStore& store);

    // What a client sends: this build's developer credentials (ScreenScraperDevCredentials) and the login, if there is one.
    [[nodiscard]] static ScreenScraperCredentials MakeCredentials(const std::optional<GenericData::GDLogin>& login);
    // The same with developer credentials that are given (tests, or a person's own application registration).
    [[nodiscard]] static ScreenScraperCredentials MakeCredentials(const std::optional<GenericData::GDLogin>& login, const std::string& devId, const std::string& devPassword);

    // Tests the login the client was made with: one ssuserInfos call, which returns the account's limits or the failure (AuthFailed for a
    // login that was refused).
    [[nodiscard]] static std::expected<ScreenScraperUserInfo, ScreenScraperFailure> Test(const ScreenScraperClient& client,
                                                                                         const std::atomic<bool>* cancel = nullptr);
};

} // namespace RetroManager
