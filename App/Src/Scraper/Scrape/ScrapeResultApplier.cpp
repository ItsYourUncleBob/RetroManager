#include "Scraper/Scrape/ScrapeResultApplier.h"

#include <exception>
#include <format>
#include <map>
#include <memory>
#include <set>

#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "GDAddChildCommand.h"
#include "GDCreateCompleters.h"
#include "GDRegistry.h"
#include "GDRemoveCommand.h"
#include "GDSetPropertyCommand.h"
#include "GDTransaction.h"
#include "Scraper/Cache/CacheEnumNames.h"
#include "Value.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

template <class T>
T* FindChild(GDItem& parent)
{
    for (const auto& child : parent.Children())
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    return nullptr;
}

// Everything one Apply call needs; the commands go into one transaction.
class Session
{
public:
    Session(GDDocument& document, GDTransaction& transaction, const MediaCacheStore& cache, ScrapeApplyReport& report)
        : m_document(document), m_transaction(transaction), m_cache(cache), m_report(report)
    {
    }

    void Run(GDItem& scrapedData, GDItem& systems, const ScrapeRunResult& run);

private:
    void Note(std::string text)
    {
        if (m_report.notes.size() < 50)
            m_report.notes.push_back(std::move(text));
    }
    RetroSystem* FindRetroSystem(GDItem& systems, const std::string& systemId) const;
    ScraperSystem* ScraperSystemOf(GDItem& scrapedData, RetroSystem& system);
    ScraperGame* ScraperGameOf(ScraperSystem& system, const ScrapeSlotResult& result);
    void SetText(GDObject& object, const char* property, const std::string& value);
    void SetBool(GDObject& object, const char* property, bool value);
    bool Add(GDItem& parent, std::unique_ptr<GDItem> child);
    bool Remove(GDItem& item);
    void ApplyGameResult(ScraperGame& game, const ScrapeSlotResult& result, std::set<ScraperGameMedia*>& touched);
    void ApplySystemResult(ScraperSystem& system, const ScrapeSlotResult& result);
    static void CopyMediaFields(ScraperMedia& media, const MediaRecord& record);

    GDDocument& m_document;
    GDTransaction& m_transaction;
    const MediaCacheStore& m_cache;
    ScrapeApplyReport& m_report;
};

RetroSystem* Session::FindRetroSystem(GDItem& systems, const std::string& systemId) const
{
    for (const auto& child : systems.Children())
        if (auto* system = dynamic_cast<RetroSystem*>(child.get()))
            if (system->System() == systemId || (system->System().empty() && system->Name() == systemId))
                return system;
    return nullptr;
}

ScraperSystem* Session::ScraperSystemOf(GDItem& scrapedData, RetroSystem& system)
{
    for (const auto& child : scrapedData.Children())
        if (auto* scraped = dynamic_cast<ScraperSystem*>(child.get()))
            if (scraped->SystemRef().id == system.Id())
                return scraped;
    auto created = GDRegistry::Instance().Create<ScraperSystem>(CreateMode::New);
    created->SetName(scrapedData.MakeUniqueChildName(system.Name()));
    created->SetSystemRef(ObjectRef{system.Id(), nullptr});
    ScraperSystem* raw = created.get();
    GDCreateCompleters::Complete(*created, m_document, scrapedData);
    if (!Add(scrapedData, std::move(created)))
        return nullptr;
    ++m_report.systemsCreated;
    return raw;
}

ScraperGame* Session::ScraperGameOf(ScraperSystem& system, const ScrapeSlotResult& result)
{
    for (const auto& child : system.Children())
        if (auto* game = dynamic_cast<ScraperGame*>(child.get()))
            if (game->GameRef().id == result.gameId)
                return game;
    auto created = GDRegistry::Instance().Create<ScraperGame>(CreateMode::New);
    created->SetName(system.MakeUniqueChildName(result.gameName.empty() ? "Game" : result.gameName));
    created->SetGameRef(ObjectRef{result.gameId, nullptr});
    ScraperGame* raw = created.get();
    GDCreateCompleters::Complete(*created, m_document, system);
    if (!Add(system, std::move(created)))
        return nullptr;
    ++m_report.gamesCreated;
    return raw;
}

bool Session::Add(GDItem& parent, std::unique_ptr<GDItem> child)
{
    auto command = GDAddChildCommand::Create(parent, std::move(child));
    if (!command)
    {
        Note("a node could not be added: " + command.error().ToString());
        return false;
    }
    m_transaction.Execute(std::move(*command));
    return true;
}

bool Session::Remove(GDItem& item)
{
    auto command = GDRemoveCommand::Create(item);
    if (!command)
    {
        Note("a stale node could not be removed: " + command.error().ToString());
        return false;
    }
    m_transaction.Execute(std::move(*command));
    ++m_report.staleRemoved;
    return true;
}

void Session::SetText(GDObject& object, const char* property, const std::string& value)
{
    auto set = GDSetPropertyCommand::Create(object, property, Value::From(value));
    if (!set)
    {
        Note(std::format("{} could not be set: {}", property, set.error().ToString()));
        return;
    }
    m_transaction.Execute(std::move(*set));
}

void Session::SetBool(GDObject& object, const char* property, bool value)
{
    auto set = GDSetPropertyCommand::Create(object, property, Value::From(value));
    if (!set)
    {
        Note(std::format("{} could not be set: {}", property, set.error().ToString()));
        return;
    }
    m_transaction.Execute(std::move(*set));
}

void Session::CopyMediaFields(ScraperMedia& media, const MediaRecord& record)
{
    media.SetSourceUrl(record.sourceUrl.text);
    media.SetCrc(record.crc.text);
    media.SetRegion(record.region.text);
    media.SetStorageLocation(record.storageLocation.text);
    media.SetFileSize(record.fileSize);
    media.SetSource(record.Source());
}

void Session::ApplyGameResult(ScraperGame& game, const ScrapeSlotResult& result, std::set<ScraperGameMedia*>& touched)
{
    // The node of the slot, if there is one.
    ScraperGameMedia* own = nullptr;
    for (const auto& child : game.Children())
        if (auto* media = dynamic_cast<ScraperGameMedia*>(child.get()))
            if (media->ConfigRefRef().id == result.slotId)
            {
                own = media;
                break;
            }
    if (own != nullptr && own->Locked())
        return;
    if (own != nullptr)
    {
        if (own->Id() != result.staleNodeId)
        {
            // It has a file (or the run did not know of it): left as it is.
            touched.insert(own);
            return;
        }
        // Its file was gone: it goes, and the new one (if any) takes its place.
        if (!Remove(*own))
            return;
        own = nullptr;
    }
    else if (!result.staleNodeId.IsNull())
    {
        // The stale node was removed by someone else meanwhile: nothing to remove.
    }

    const bool makesNode = result.hasRecord && (result.outcome == ScrapeOutcome::Downloaded || result.outcome == ScrapeOutcome::FromCache ||
                                                result.outcome == ScrapeOutcome::Seeded || result.outcome == ScrapeOutcome::StaticFile);
    if (!makesNode)
        return;
    auto created = GDRegistry::Instance().Create<ScraperGameMedia>(CreateMode::New);
    created->SetName(game.MakeUniqueChildName(CacheEnumNames::GameMediaType(result.record.mediaType)));
    created->SetMediaType(result.record.MediaType());
    created->SetConfigRefRef(ObjectRef{result.slotId, nullptr});
    CopyMediaFields(*created, result.record);
    ScraperGameMedia* raw = created.get();
    GDCreateCompleters::Complete(*created, m_document, game);
    if (Add(game, std::move(created)))
    {
        ++m_report.gameMediaCreated;
        touched.insert(raw);
    }
}

void Session::ApplySystemResult(ScraperSystem& system, const ScrapeSlotResult& result)
{
    if (!result.hasRecord || (result.outcome != ScrapeOutcome::SystemImage && result.outcome != ScrapeOutcome::StaticFile))
        return;
    const SystemImageMediaType type = result.record.SystemMediaType();
    for (const auto& child : system.Children())
        if (auto* media = dynamic_cast<ScraperSystemMedia*>(child.get()))
            if (media->MediaType() == type)
            {
                if (media->Id() != result.staleNodeId)
                    return;
                if (!Remove(*media))
                    return;
                break;
            }
    auto created = GDRegistry::Instance().Create<ScraperSystemMedia>(CreateMode::New);
    created->SetName(system.MakeUniqueChildName(CacheEnumNames::SystemMediaType(result.record.systemMediaType)));
    created->SetMediaType(type);
    CopyMediaFields(*created, result.record);
    GDCreateCompleters::Complete(*created, m_document, system);
    if (Add(system, std::move(created)))
        ++m_report.systemMediaCreated;
}

void Session::Run(GDItem& scrapedData, GDItem& systems, const ScrapeRunResult& run)
{
    // Group the results by system, then by game, in the order they were made.
    std::map<std::string, std::vector<const ScrapeSlotResult*>> bySystem;
    for (const ScrapeSlotResult& result : run.slots)
        if (result.outcome != ScrapeOutcome::Skipped)
            bySystem[result.systemId].push_back(&result);
    std::map<std::string, std::vector<const ScrapeLearnedGameId*>> learnedBySystem;
    for (const ScrapeLearnedGameId& learned : run.learnedIds)
        learnedBySystem[learned.systemId].push_back(&learned);
    for (const auto& [systemId, learned] : learnedBySystem)
        bySystem[systemId];

    for (const auto& [systemId, results] : bySystem)
    {
        RetroSystem* retroSystem = FindRetroSystem(systems, systemId);
        if (retroSystem == nullptr)
        {
            Note(std::format("the system '{}' is no longer in the project; its results were not applied", systemId));
            continue;
        }
        // A system that only has results that change nothing does not get a node.
        bool needsSystem = false;
        for (const ScrapeSlotResult* result : results)
            if (result->hasRecord || !result->staleNodeId.IsNull())
                needsSystem = true;
        if (!learnedBySystem[systemId].empty())
            needsSystem = true;
        if (!needsSystem)
            continue;
        ScraperSystem* system = ScraperSystemOf(scrapedData, *retroSystem);
        if (system == nullptr)
            continue;

        std::set<ScraperGameMedia*> touched;
        std::map<UniqueId, ScraperGame*> games;
        const auto gameFor = [&](const ScrapeSlotResult& result, bool create) -> ScraperGame* {
            if (const auto found = games.find(result.gameId); found != games.end())
                return found->second;
            ScraperGame* game = nullptr;
            for (const auto& child : system->Children())
                if (auto* candidate = dynamic_cast<ScraperGame*>(child.get()))
                    if (candidate->GameRef().id == result.gameId)
                        game = candidate;
            if (game == nullptr && create)
                game = ScraperGameOf(*system, result);
            if (game != nullptr)
                games[result.gameId] = game;
            return game;
        };

        for (const ScrapeSlotResult* result : results)
        {
            if (result->isSystemSlot)
            {
                ApplySystemResult(*system, *result);
                continue;
            }
            if (m_document.Find(result->gameId) == nullptr)
            {
                Note(std::format("the game '{}' is no longer in the project; its results were not applied", result->gameName));
                continue;
            }
            const bool changesSomething = result->hasRecord || !result->staleNodeId.IsNull();
            ScraperGame* game = gameFor(*result, changesSomething);
            if (game == nullptr)
                continue;
            ApplyGameResult(*game, *result, touched);
        }

        // The name the game's cache records are stored under is fixed at its first scrape.
        for (const ScrapeSlotResult* result : results)
        {
            if (result->isSystemSlot || !result->cacheNameIsNew || !result->hasRecord)
                continue;
            ScraperGame* game = gameFor(*result, false);
            if (game != nullptr && game->CacheName().empty())
            {
                SetText(*game, "CacheName", result->cacheName);
                ++m_report.cacheNamesFixed;
            }
        }
        for (const ScrapeLearnedGameId* learned : learnedBySystem[systemId])
        {
            ScrapeSlotResult key;
            key.gameId = learned->gameId;
            key.gameName = learned->gameName;
            ScraperGame* game = gameFor(key, true);
            if (game == nullptr)
                continue;
            if (game->CacheName().empty() && learned->cacheNameIsNew)
            {
                SetText(*game, "CacheName", learned->cacheName);
                ++m_report.cacheNamesFixed;
            }
            if (game->ScreenScraperGameId().empty())
            {
                SetText(*game, "ScreenScraperGameId", learned->screenScraperGameId);
                ++m_report.gameIdsLearned;
            }
        }

        // HasAlternatives: more than one version of the image in the cache.
        for (ScraperGameMedia* media : touched)
        {
            if (media->Locked() || media->Source() == MediaSource::Local)
                continue;
            const auto* owner = dynamic_cast<const ScraperGame*>(media->Owner());
            const auto* retroGame = dynamic_cast<const RetroGame*>(owner != nullptr ? m_document.Find(owner->GameRef().id) : nullptr);
            if (owner == nullptr || retroGame == nullptr)
                continue;
            const std::string name = owner->CacheName().empty() ? retroGame->Name() : owner->CacheName();
            std::int32_t platform = 0;
            bool platformKnown = false;
            for (const ScrapeSlotResult* result : results)
                if (result->hasRecord && result->gameId == owner->GameRef().id)
                {
                    platform = result->record.platform;
                    platformKnown = true;
                    break;
                }
            if (!platformKnown)
                continue;
            const bool wanted = m_cache.CountForGameAndType(platform, name, static_cast<std::int32_t>(media->MediaType())) > 1;
            if (media->HasAlternatives() != wanted)
            {
                SetBool(*media, "HasAlternatives", wanted);
                ++m_report.hasAlternativesChanged;
            }
        }
    }
}

} // namespace

std::expected<ScrapeApplyReport, Error> ScrapeResultApplier::Apply(GDDocument& document, GDCommandStack& stack, const ScrapeRunResult& run,
                                                                    const MediaCacheStore& cache, std::string undoText)
{
    ScrapeApplyReport report;
    GDItem* root = document.Root();
    if (dynamic_cast<RetroProject*>(root) == nullptr)
        return std::unexpected(Error("The document is not a RetroManager project"));
    GDItem* games = FindChild<GamesData>(*root);
    GDItem* systems = games != nullptr ? FindChild<RetroSystems>(*games) : nullptr;
    GDItem* scraper = FindChild<ScraperData>(*root);
    GDItem* scrapedData = scraper != nullptr ? FindChild<ScrapedData>(*scraper) : nullptr;
    if (systems == nullptr || scrapedData == nullptr)
        return std::unexpected(Error("The project has no systems or scraped data"));

    try
    {
        GDTransaction transaction(stack, std::move(undoText));
        Session session(document, transaction, cache, report);
        session.Run(*scrapedData, *systems, run);
        const std::size_t changes = report.systemsCreated + report.gamesCreated + report.gameMediaCreated + report.systemMediaCreated + report.staleRemoved +
                                    report.cacheNamesFixed + report.gameIdsLearned + report.hasAlternativesChanged;
        report.changed = changes > 0;
        if (report.changed)
            transaction.Commit();
    }
    catch (const std::exception& exception)
    {
        return std::unexpected(Error(std::string("Applying the scrape results failed: ") + exception.what()));
    }
    return report;
}

} // namespace RetroManager
