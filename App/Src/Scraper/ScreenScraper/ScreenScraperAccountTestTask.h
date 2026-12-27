#pragma once

#include <atomic>
#include <memory>
#include <optional>
#include <string>

#include "GDHttpClient.h"
#include "GDLogin.h"
#include "GDWorkerTask.h"
#include "Scraper/ScreenScraper/ScreenScraperUserInfo.h"

namespace RetroManager
{

// "Test" of the ScreenScraper Account dialog on a worker: one ssuserInfos call with the given login (or anonymously when there is none) and
// the given developer credentials. The password lives in the task's copy of the login only; no text of the result holds it. Read the result
// on the main thread after delivery.
class ScreenScraperAccountTestTask : public GenericData::GDWorkerTask
{
public:
    ScreenScraperAccountTestTask(std::shared_ptr<GenericData::GDHttpClient> http, std::string devId, std::string devPassword,
                                 std::optional<GenericData::GDLogin> login, std::shared_ptr<std::atomic<bool>> cancel)
        : m_http(std::move(http)), m_devId(std::move(devId)), m_devPassword(std::move(devPassword)), m_login(std::move(login)), m_cancel(std::move(cancel))
    {
    }
    void Run() override;

    // True when ScreenScraper answered and accepted the login; `Info` holds the account's limits then.
    [[nodiscard]] bool Succeeded() const { return m_succeeded; }
    [[nodiscard]] const ScreenScraperUserInfo& Info() const { return m_info; }
    // Why it failed (empty on success); never holds a credential or a URL.
    [[nodiscard]] const std::string& Failure() const { return m_failure; }

private:
    std::shared_ptr<GenericData::GDHttpClient> m_http;
    std::string m_devId;
    std::string m_devPassword;
    std::optional<GenericData::GDLogin> m_login;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    bool m_succeeded = false;
    ScreenScraperUserInfo m_info;
    std::string m_failure;
};

} // namespace RetroManager