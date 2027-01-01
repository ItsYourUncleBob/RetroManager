#include "Scraper/Scrape/ScreenScraperGameCatalog.h"

#include <chrono>
#include <thread>

#include "Scraper/Cache/QtDateTime.h"
#include "Scraper/ScreenScraper/ScreenScraperErrors.h"
#include "Scraper/ScreenScraper/ScreenScraperParser.h"
#include "Scraper/ScreenScraper/ScreenScraperRawStore.h"

namespace RetroManager
{

namespace
{

// An empty text is stored as a null string, as the real cache has it.
CacheString Str(const std::string& text)
{
    return text.empty() ? CacheString() : CacheString(text);
}

std::shared_ptr<ScreenScraperAnswer> FromShard(const ScreenScraperCacheGame& entry)
{
    auto answer = std::make_shared<ScreenScraperAnswer>();
    answer->found = entry.found;
    answer->fromShard = true;
    answer->gameId = entry.gameId.text;
    answer->systemId = entry.systemeId.text;
    for (const ScreenScraperCacheMedia& media : entry.medias)
    {
        ScreenScraperMediaEntry out;
        out.type = media.type.text;
        out.parent = media.parent.text;
        out.region = media.region.text;
        out.support = media.support.text;
        out.crc = media.crc.text;
        out.md5 = media.md5.text;
        out.sha1 = media.sha1.text;
        out.format = media.format.text;
        out.size = media.fileSize;
        answer->medias.push_back(std::move(out));
    }
    return answer;
}

} // namespace

ScreenScraperGameCatalog::ScreenScraperGameCatalog(const ScreenScraperClient& client, ScreenScraperThrottle& throttle, ScrapeCacheAccess& cache,
                                                   ScrapeRunState& state, const ScrapeEngineOptions& options)
    : m_client(client), m_throttle(throttle), m_cache(cache), m_state(state), m_options(options)
{
}

bool ScreenScraperGameCatalog::SwitchesOff(ScreenScraperError error)
{
    switch (error)
    {
    case ScreenScraperError::AuthFailed:
    case ScreenScraperError::ApiClosed:
    case ScreenScraperError::SoftwareNameBlacklisted:
    case ScreenScraperError::DailyQuotaExceeded:
    case ScreenScraperError::TooManyUnrecognized:
        return true;
    default:
        return false;
    }
}

ScreenScraperFailure ScreenScraperGameCatalog::OffFailure() const
{
    return ScreenScraperFailure{ScreenScraperError::ApiClosed, 0, "ScreenScraper is off for this run: " + m_state.ScreenScraperOffReason()};
}

bool ScreenScraperGameCatalog::Sleep(int ms) const
{
    int left = ms;
    while (left > 0)
    {
        if (m_state.Cancelled())
            return false;
        const int step = left < 50 ? left : 50;
        std::this_thread::sleep_for(std::chrono::milliseconds(step));
        left -= step;
    }
    return !m_state.Cancelled();
}

std::optional<bool> ScreenScraperGameCatalog::StoredNotGame(const std::filesystem::path& cacheRoot, const std::string& systemId, const std::string& gameId)
{
    if (gameId.empty())
        return std::nullopt;
    const auto stored = ScreenScraperRawStore::Load(cacheRoot, systemId, gameId);
    if (!stored || !stored->has_value())
        return std::nullopt;
    const auto info = ScreenScraperParser::ParseGameInfo(**stored);
    return info ? info->notGame : std::nullopt;
}

ScreenScraperGameCatalog::Answer ScreenScraperGameCatalog::Get(const ScrapeSystemWork& system, const ScrapeGameWork& game, bool ignoreShard)
{
    Answer answer = Remembered(system, game, ignoreShard);
    // Every game that asked, not only the one whose query it was (games can share a cache name).
    if (answer && (*answer)->notGame.value_or(false))
        m_state.AddNotGame(system.systemId, game.gameId, game.name);
    return answer;
}

ScreenScraperGameCatalog::Answer ScreenScraperGameCatalog::Remembered(const ScrapeSystemWork& system, const ScrapeGameWork& game, bool ignoreShard)
{
    if (!m_state.ScreenScraperEnabled())
        return std::unexpected(OffFailure());
    const std::string key = system.systemId + "\n" + game.cacheName;
    std::shared_ptr<Entry> entry;
    bool mine = false;
    {
        std::unique_lock lock(m_mutex);
        auto found = m_games.find(key);
        if (found == m_games.end())
        {
            entry = std::make_shared<Entry>();
            m_games.emplace(key, entry);
            mine = true;
        }
        else
        {
            entry = found->second;
            m_changed.wait(lock, [&entry] { return entry->done; });
            // An answer that came from the shard is not the answer to "ask again, whatever the shard says" (Scrape Metadata, for a game whose stored answer is
            // missing): that asker starts a query of its own and its answer replaces the remembered one.
            if (!ignoreShard || !entry->answer || !(*entry->answer)->fromShard)
                return entry->answer;
            entry = std::make_shared<Entry>();
            found->second = entry;
            mine = true;
        }
    }
    (void)mine;
    Answer answer = Fetch(system, game, ignoreShard);
    {
        const std::scoped_lock lock(m_mutex);
        entry->answer = answer;
        entry->done = true;
        // A cancelled attempt is not an answer: the next asker (the run is ending anyway) starts again.
        if (!answer && answer.error().error == ScreenScraperError::Cancelled)
            m_games.erase(key);
    }
    m_changed.notify_all();
    return answer;
}

ScreenScraperGameCatalog::Answer ScreenScraperGameCatalog::Fetch(const ScrapeSystemWork& system, const ScrapeGameWork& game, bool ignoreShard)
{
    // The shard first: whatever its age (an answer is old but still true; refreshing is a separate, explicit action).
    if (!ignoreShard)
        if (const std::optional<ScreenScraperCacheGame> cached = m_cache.FindShardEntry(system.systemId, game.cacheName))
        {
            const std::shared_ptr<ScreenScraperAnswer> answer = FromShard(*cached);
            if (answer->found)
                answer->notGame = StoredNotGame(m_cache.CacheRoot(), system.systemId, answer->gameId);
            return std::shared_ptr<const ScreenScraperAnswer>(answer);
        }

    ScreenScraperGameQuery query;
    if (!game.screenScraperGameId.empty())
        query.gameId = game.screenScraperGameId;
    else
    {
        query.systemId = std::to_string(system.screenScraperId);
        query.md5 = game.md5;
        query.crc32 = game.crc32;
        query.sha1 = game.sha1;
        query.romName = game.romFileName;
    }
    bool sizeRead = false;

    ScreenScraperFailure last;
    const int attempts = m_options.gameInfoAttempts < 1 ? 1 : m_options.gameInfoAttempts;
    for (int attempt = 1; attempt <= attempts; ++attempt)
    {
        if (m_state.Cancelled())
            return std::unexpected(ScreenScraperFailure{ScreenScraperError::Cancelled, 0, "cancelled"});
        if (!m_state.ScreenScraperEnabled())
            return std::unexpected(OffFailure());

        // The ROM's size, once, when a request is really about to be made, and before a permit is held. A lookup by game id sends nothing else.
        if (!sizeRead && query.gameId.empty())
        {
            query.romSize = m_options.readRomSize(game.romSourceFolder, game.romSystemFolder, game.romPath);
            sizeRead = true;
        }

        std::expected<ScreenScraperGameInfo, ScreenScraperFailure> info = std::unexpected(ScreenScraperFailure{});
        {
            auto permit = m_throttle.Acquire(&m_state.CancelFlag());
            if (!permit)
            {
                if (permit.error().error == ScreenScraperError::DailyQuotaExceeded)
                    m_state.DisableScreenScraper(std::string(ScreenScraperErrors::Describe(ScreenScraperError::DailyQuotaExceeded)));
                return std::unexpected(permit.error());
            }
            m_state.CountHttp();
            m_state.CountGameInfo();
            info = m_client.GameInfo(query, &m_state.CancelFlag());
            m_state.SetScreenScraperRemaining(m_throttle.DailyRemaining());
        }

        if (info)
        {
            auto answer = std::make_shared<ScreenScraperAnswer>();
            answer->found = true;
            answer->gameId = info->gameId;
            answer->systemId = info->systemId;
            answer->medias = info->medias;
            answer->notGame = info->notGame;

            ScreenScraperCacheGame entry;
            entry.gameName = CacheString(game.cacheName);
            entry.gameId = Str(info->gameId);
            entry.systemeId = Str(info->systemId);
            entry.lastFetched = QtDateTime::NowLocal();
            entry.found = true;
            for (const ScreenScraperMediaEntry& media : info->medias)
            {
                ScreenScraperCacheMedia out;
                out.type = Str(media.type);
                out.parent = Str(media.parent);
                out.region = Str(media.region);
                out.support = Str(media.support);
                out.crc = Str(media.crc);
                out.md5 = Str(media.md5);
                out.sha1 = Str(media.sha1);
                out.format = Str(media.format);
                out.fileSize = media.size;
                entry.medias.push_back(std::move(out));
            }
            m_cache.StoreShardEntry(system.systemId, std::move(entry));
            if (!info->gameId.empty() && !info->scrubbedJson.empty())
                (void)ScreenScraperRawStore::Save(m_cache.CacheRoot(), system.systemId, info->gameId, info->scrubbedJson);
            return std::shared_ptr<const ScreenScraperAnswer>(answer);
        }

        last = info.error();
        if (last.error == ScreenScraperError::Cancelled)
            return std::unexpected(last);
        if (last.error == ScreenScraperError::NotFound)
        {
            ScreenScraperCacheGame entry;
            entry.gameName = CacheString(game.cacheName);
            entry.lastFetched = QtDateTime::NowLocal();
            entry.found = false;
            m_cache.StoreShardEntry(system.systemId, std::move(entry));
            auto answer = std::make_shared<ScreenScraperAnswer>();
            answer->found = false;
            return std::shared_ptr<const ScreenScraperAnswer>(answer);
        }
        if (SwitchesOff(last.error))
        {
            m_state.DisableScreenScraper(std::string(ScreenScraperErrors::Describe(last.error)));
            if (last.error == ScreenScraperError::DailyQuotaExceeded)
                m_throttle.MarkDailyQuotaReached();
            return std::unexpected(last);
        }
        // Transient: wait and ask again.
        if (attempt < attempts && !Sleep(m_options.gameInfoBackoffMs * attempt))
            return std::unexpected(ScreenScraperFailure{ScreenScraperError::Cancelled, 0, "cancelled"});
    }
    return std::unexpected(last);
}

std::expected<std::shared_ptr<const ScreenScraperSystemInfo>, ScreenScraperFailure> ScreenScraperGameCatalog::GetSystem(int screenScraperSystemId)
{
    const std::scoped_lock lock(m_systemMutex);
    if (!m_state.ScreenScraperEnabled())
        return std::unexpected(OffFailure());
    if (!m_systemListDone)
    {
        if (m_state.Cancelled())
            return std::unexpected(ScreenScraperFailure{ScreenScraperError::Cancelled, 0, "cancelled"});
        auto permit = m_throttle.Acquire(&m_state.CancelFlag());
        if (!permit)
        {
            if (permit.error().error == ScreenScraperError::DailyQuotaExceeded)
                m_state.DisableScreenScraper(std::string(ScreenScraperErrors::Describe(ScreenScraperError::DailyQuotaExceeded)));
            return std::unexpected(permit.error());
        }
        m_state.CountHttp();
        m_state.CountSystemList();
        m_systems = m_client.SystemList(&m_state.CancelFlag());
        m_state.SetScreenScraperRemaining(m_throttle.DailyRemaining());
        if (!m_systems && m_systems.error().error == ScreenScraperError::Cancelled)
            return std::unexpected(m_systems.error());
        if (!m_systems && SwitchesOff(m_systems.error().error))
            m_state.DisableScreenScraper(std::string(ScreenScraperErrors::Describe(m_systems.error().error)));
        // Tried once per run, whatever came of it.
        m_systemListDone = true;
    }
    if (!m_systems)
        return std::unexpected(m_systems.error());
    const std::string wanted = std::to_string(screenScraperSystemId);
    for (const ScreenScraperSystemInfo& info : *m_systems)
        if (info.systemId == wanted)
            return std::make_shared<const ScreenScraperSystemInfo>(info);
    return std::unexpected(ScreenScraperFailure{ScreenScraperError::NotFound, 0, "ScreenScraper has no such system"});
}

} // namespace RetroManager
