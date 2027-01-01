#pragma once

#include <condition_variable>
#include <expected>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "Scraper/Scrape/ScrapeCacheAccess.h"
#include "Scraper/Scrape/ScrapeEngineOptions.h"
#include "Scraper/Scrape/ScrapeRunState.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"
#include "Scraper/ScreenScraper/ScreenScraperClient.h"
#include "Scraper/ScreenScraper/ScreenScraperThrottle.h"

namespace RetroManager
{

// What ScreenScraper knows about one game: from the shard, or from one live query.
struct ScreenScraperAnswer
{
    // False: ScreenScraper does not know the game (a definitive answer).
    bool found = false;
    std::string gameId;
    // ScreenScraper's own system id of the answer (the one a media URL needs).
    std::string systemId;
    std::vector<ScreenScraperMediaEntry> medias;
    // ScreenScraper says the file is not a game. For an answer from the shard it is read from the stored raw answer; no value when unknown.
    std::optional<bool> notGame;
    bool fromShard = false;
};

// The ScreenScraper answers of one run (plan 7.4). One live query per game per run: the slots of a game that arrive at the same time wait for
// the one that asks. The shard entry wins when there is one, whatever its age; a live answer is written to the shard and the raw store; a
// definitive "not found" is written to the shard (found = false); an error is never written. Errors that mean ScreenScraper cannot be used
// (login refused, software name refused, closed to the account, daily quota, too many unrecognised games) switch ScreenScraper off for the
// rest of the run (ScrapeRunState::DisableScreenScraper); other errors are retried, then reported for this run only.
class ScreenScraperGameCatalog
{
public:
    using Answer = std::expected<std::shared_ptr<const ScreenScraperAnswer>, ScreenScraperFailure>;

    ScreenScraperGameCatalog(const ScreenScraperClient& client, ScreenScraperThrottle& throttle, ScrapeCacheAccess& cache, ScrapeRunState& state,
                             const ScrapeEngineOptions& options);

    // Blocks until the answer is there (a shard hit returns at once; `ignoreShard` asks ScreenScraper again, for a refresh, also when an earlier asker of this run was answered from the shard). The game's identity: its id when it has one, else the hashes.
    [[nodiscard]] Answer Get(const ScrapeSystemWork& system, const ScrapeGameWork& game, bool ignoreShard = false);

    // The systems of ScreenScraper (one query per run, kept in memory); the entry of a system id, or an error.
    [[nodiscard]] std::expected<std::shared_ptr<const ScreenScraperSystemInfo>, ScreenScraperFailure> GetSystem(int screenScraperSystemId);

    // True for the errors that switch ScreenScraper off.
    [[nodiscard]] static bool SwitchesOff(ScreenScraperError error);

    // The "notgame" flag of the answer stored for a game id (ScreenScraperRawStore); no value when there is no readable answer or it does not say.
    // The shard does not hold the flag (its file format is the old tool's).
    [[nodiscard]] static std::optional<bool> StoredNotGame(const std::filesystem::path& cacheRoot, const std::string& systemId, const std::string& gameId);

private:
    struct Entry
    {
        bool done = false;
        Answer answer = std::unexpected(ScreenScraperFailure{});
    };

    // Get without the noting of a game that is not a game.
    Answer Remembered(const ScrapeSystemWork& system, const ScrapeGameWork& game, bool ignoreShard);
    Answer Fetch(const ScrapeSystemWork& system, const ScrapeGameWork& game, bool ignoreShard);
    // Waits `ms` in short steps; false when the run was cancelled meanwhile.
    bool Sleep(int ms) const;
    ScreenScraperFailure OffFailure() const;

    const ScreenScraperClient& m_client;
    ScreenScraperThrottle& m_throttle;
    ScrapeCacheAccess& m_cache;
    ScrapeRunState& m_state;
    ScrapeEngineOptions m_options;

    std::mutex m_mutex;
    std::condition_variable m_changed;
    std::map<std::string, std::shared_ptr<Entry>> m_games;

    std::mutex m_systemMutex;
    bool m_systemListDone = false;
    std::expected<std::vector<ScreenScraperSystemInfo>, ScreenScraperFailure> m_systems = std::unexpected(ScreenScraperFailure{});
};

} // namespace RetroManager
