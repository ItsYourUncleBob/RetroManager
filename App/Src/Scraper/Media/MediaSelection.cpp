#include "Scraper/Media/MediaSelection.h"

#include <algorithm>

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Scraper/GameMediaSourceConfig.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "Data/Scraper/SystemMediaSourceConfig.h"
#include "GDRegistry.h"
#include "Scraper/Cache/CacheEnumNames.h"
#include "Scraper/Cache/CacheFileIo.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Media/AlternativesCollector.h"
#include "Scraper/Media/MediaCacheSession.h"
#include "Scraper/Media/MediaNodeEdit.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Scraper/Scrape/ScrapedNodes.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

std::string SystemIdOf(const RetroSystem& system)
{
    return system.System().empty() ? std::string(system.Name()) : system.System();
}

// The record of this game that shows the same picture as `chosen` (same URL or CRC, same media type) with a file, or null.
const MediaRecord* OwnTwin(MediaCacheSession& session, const std::filesystem::path& root, const std::string& systemId, std::int32_t platform,
                           const std::string& cacheName, const MediaRecord& chosen)
{
    for (const MediaRecord* record : session.Store().RecordsForGameAndType(platform, cacheName, chosen.mediaType))
        if (!record->isPeekedOnly && !record->isSystemMedia && AlternativesCollector::SamePicture(*record, chosen))
        {
            std::error_code ec;
            if (std::filesystem::is_regular_file(ScrapeCachePaths::ResolveStorageLocation(root, systemId, record->storageLocation.text), ec))
                return record;
        }
    return nullptr;
}

} // namespace

std::expected<SelectionResult, Error> MediaSelection::ApplyToGame(const GameMediaTarget& target, const MediaRecord& chosen)
{
    if (target.document == nullptr || target.stack == nullptr || target.table == nullptr || target.game == nullptr)
        return std::unexpected(Error("The selection is missing its project, command stack, system table or game"));
    if (chosen.isSystemMedia || chosen.isPeekedOnly || chosen.storageLocation.text.empty())
        return std::unexpected(Error("This record has no image of a game to choose"));
    const auto* retroSystem = dynamic_cast<const RetroSystem*>(target.game->Owner());
    if (retroSystem == nullptr)
        return std::unexpected(Error("The game is not in a system"));
    const std::string systemId = SystemIdOf(*retroSystem);
    const RetroSystemInfo* info = target.table->Find(systemId);
    if (info == nullptr)
        return std::unexpected(Error("The system '" + systemId + "' is not in the system table"));
    auto root = ScrapeServices::ResolveCacheRoot(*target.document);
    if (!root)
        return std::unexpected(root.error());
    if (chosen.platform != info->cacheId)
        return std::unexpected(Error("The image belongs to another system than the game"));
    std::error_code ec;
    if (!std::filesystem::is_regular_file(ScrapeCachePaths::ResolveStorageLocation(*root, systemId, chosen.storageLocation.text), ec))
        return std::unexpected(Error("The image file is missing", ScrapeCachePaths::ResolveStorageLocation(*root, systemId, chosen.storageLocation.text)));

    ScrapedSlotResolver resolver(*target.document);
    const std::string cacheName = resolver.ResolveGame(*target.game, false).cacheName;

    std::unique_ptr<MediaCacheSession> ownSession;
    MediaCacheSession* session = target.session;
    if (session == nullptr)
    {
        auto opened = MediaCacheSession::Open(*root);
        if (!opened)
            return std::unexpected(opened.error());
        ownSession = std::move(*opened);
        session = ownSession.get();
    }

    SelectionResult result;
    // The cache side: the record this game's node will mirror.
    MediaRecord applied = chosen;
    const bool inPlace = ScrapeCachePaths::IsAbsoluteLocation(chosen.storageLocation.text);
    if (chosen.gameName.text != cacheName)
    {
        if (inPlace)
        {
            // A file used in place needs no copy: this game gets a record of its own that names the same file.
            const MediaRecord* own = nullptr;
            for (const MediaRecord* record : session->Store().RecordsForGameAndType(info->cacheId, cacheName, chosen.mediaType))
                if (record->storageLocation.text == chosen.storageLocation.text)
                    own = record;
            if (own != nullptr)
                applied = *own;
            else
            {
                MediaRecord copy = chosen;
                copy.id = 0;
                copy.gameName = CacheString(cacheName);
                copy.preferredForTypes.clear();
                copy.preferredForSystemTypes.clear();
                applied = session->Access().AddRecord(copy);
            }
        }
        else if (const MediaRecord* twin = OwnTwin(*session, *root, systemId, info->cacheId, cacheName, chosen))
            applied = *twin;
        else
        {
            // Filed under another game: this game gets a copy in its own folder, with a record of its own (as a scrape does it).
            const std::filesystem::path from = ScrapeCachePaths::ResolveStorageLocation(*root, systemId, chosen.storageLocation.text);
            auto bytes = CacheFileIo::ReadAll(from);
            if (!bytes)
                return std::unexpected(bytes.error());
            const std::string extension = from.has_extension() ? from.extension().string().substr(1) : std::string("png");
            const std::string typeName = CacheEnumNames::GameMediaType(chosen.mediaType);
            const std::string location = session->Access().ReserveLocation(systemId, ScrapeCachePaths::FsSafe(cacheName), typeName, extension);
            if (location.empty())
                return std::unexpected(Error("The cache folder of the game cannot be written"));
            if (auto written = session->Access().WriteReserved(systemId, location, *bytes); !written)
            {
                session->Access().Release(systemId, location);
                return std::unexpected(written.error());
            }
            MediaRecord copy = chosen;
            copy.id = 0;
            copy.gameName = CacheString(cacheName);
            copy.storageLocation = CacheString(location);
            copy.preferredForTypes.clear();
            copy.preferredForSystemTypes.clear();
            applied = session->Access().AddRecord(copy);
            result.copiedIntoGameFolder = true;
        }
    }
    else if (const MediaRecord* stored = session->Find(chosen))
        applied = *stored;
    else
    {
        // A record the store does not list (a file used in place that was never added): added under this game.
        applied.id = 0;
        applied = session->Access().AddRecord(applied);
    }

    // The project side: one undo step.
    std::string problem;
    {
        GDTransaction transaction(*target.stack, target.undoText);
        GDItem* docRoot = target.document->Root();
        ScrapedData* scrapedData = docRoot != nullptr ? ScrapedNodes::ScrapedDataOf(*docRoot) : nullptr;
        if (scrapedData == nullptr)
            return std::unexpected(Error("The project has no scraped data"));
        bool created = false;
        ScraperSystem* scraperSystem = ScrapedNodes::FindOrCreateScraperSystem(*target.document, transaction, *scrapedData, *retroSystem, created, problem);
        if (scraperSystem == nullptr)
            return std::unexpected(Error(problem));
        ScraperGame* scraperGame =
            ScrapedNodes::FindOrCreateScraperGame(*target.document, transaction, *scraperSystem, target.game->Id(), target.game->Name(), created, problem);
        if (scraperGame == nullptr)
            return std::unexpected(Error(problem));
        if (scraperGame->CacheName().empty())
        {
            // The name the game's records are stored under is fixed by its first use.
            auto scratch = GDRegistry::Instance().Create<ScraperGame>(CreateMode::New);
            scratch->SetCacheName(cacheName);
            MediaNodeEdit::SetFrom(transaction, *scraperGame, *scratch, "CacheName", problem);
        }

        ScraperGameMedia* node = nullptr;
        if (!target.slotId.IsNull())
        {
            for (const auto& child : scraperGame->Children())
                if (auto* candidate = dynamic_cast<ScraperGameMedia*>(child.get()); candidate != nullptr && candidate->ConfigRefRef().id == target.slotId)
                {
                    node = candidate;
                    break;
                }
        }
        else
            node = target.node;
        if (node != nullptr)
            result.changed = MediaNodeEdit::Apply(transaction, *node, applied, target.lock, problem);
        else
        {
            node = MediaNodeEdit::CreateGameNode(*target.document, transaction, *scraperGame, applied, target.slotId, target.lock, problem);
            if (node == nullptr)
                return std::unexpected(Error(problem));
            result.nodeCreated = true;
        }
        result.nodeId = node->Id();
        result.changed = result.changed || result.nodeCreated || transaction.Count() > 0;
        if (transaction.Count() > 0)
            transaction.Commit();
    }
    if (!problem.empty())
        result.notes.push_back(problem);

    if (target.makePreferred)
    {
        const std::int32_t slotType = target.pinType >= 0 ? target.pinType : applied.mediaType;
        if (const MediaRecord* stored = session->Store().GetRecord(applied.id))
            result.pinned = session->Pin(*stored, slotType);
    }
    result.record = applied;
    if (ownSession != nullptr)
        if (auto saved = ownSession->Save(); !saved)
        {
            result.notes.push_back("The scrape cache could not be saved: " + std::string(saved.error().Message()));
        }
    return result;
}

std::expected<SelectionResult, Error> MediaSelection::SelectForGameSlot(GDDocument& document, GDCommandStack& stack, const RetroSystemTable& table,
                                                                        const RetroGame& game, const UniqueId& slotId, const MediaRecord& chosen,
                                                                        bool makePreferred)
{
    ScrapedSlotResolver resolver(document);
    const ResolvedSlots resolved = resolver.ResolveGame(game, false);
    const ResolvedSlot* slot = ScrapedSlotResolver::Find(resolved, slotId);
    if (slot == nullptr || slot->isSystemSlot)
        return std::unexpected(Error("The slot does not apply to this game"));
    GameMediaTarget target;
    target.document = &document;
    target.stack = &stack;
    target.table = &table;
    target.game = &game;
    target.slotId = slotId;
    target.pinType = static_cast<std::int32_t>(static_cast<const GameMediaSourceConfig*>(slot->config)->MediaType());
    target.makePreferred = makePreferred;
    target.undoText = makePreferred ? "Select and Make Preferred" : "Select";
    return ApplyToGame(target, chosen);
}

std::expected<SelectionResult, Error> MediaSelection::SelectForGameNode(GDDocument& document, GDCommandStack& stack, const RetroSystemTable& table,
                                                                        const RetroGame& game, ScraperGameMedia& node, const MediaRecord& chosen,
                                                                        bool makePreferred)
{
    GameMediaTarget target;
    target.document = &document;
    target.stack = &stack;
    target.table = &table;
    target.game = &game;
    target.node = &node;
    target.pinType = static_cast<std::int32_t>(node.MediaType());
    target.makePreferred = makePreferred;
    target.undoText = makePreferred ? "Select and Make Preferred" : "Select";
    return ApplyToGame(target, chosen);
}

std::expected<SelectionResult, Error> MediaSelection::SelectForSystemSlot(GDDocument& document, GDCommandStack& stack, const RetroSystemTable& table,
                                                                          const RetroSystem& system, const UniqueId& slotId, const MediaRecord& chosen,
                                                                          bool makePreferred)
{
    if (!chosen.isSystemMedia || chosen.isPeekedOnly || chosen.storageLocation.text.empty())
        return std::unexpected(Error("This record has no image of a system to choose"));
    const std::string systemId = SystemIdOf(system);
    const RetroSystemInfo* info = table.Find(systemId);
    if (info == nullptr)
        return std::unexpected(Error("The system '" + systemId + "' is not in the system table"));
    if (chosen.platform != info->cacheId)
        return std::unexpected(Error("The image belongs to another system"));
    auto root = ScrapeServices::ResolveCacheRoot(document);
    if (!root)
        return std::unexpected(root.error());
    std::error_code ec;
    if (!std::filesystem::is_regular_file(ScrapeCachePaths::ResolveStorageLocation(*root, systemId, chosen.storageLocation.text), ec))
        return std::unexpected(Error("The image file is missing"));

    ScrapedSlotResolver resolver(document);
    const ResolvedSlots resolved = resolver.ResolveSystem(system, true);
    const ResolvedSlot* slot = ScrapedSlotResolver::Find(resolved, slotId);
    if (slot == nullptr || !slot->isSystemSlot)
        return std::unexpected(Error("The slot does not apply to this system"));

    auto session = MediaCacheSession::Open(*root);
    if (!session)
        return std::unexpected(session.error());
    SelectionResult result;
    MediaRecord applied = chosen;
    if (const MediaRecord* stored = (*session)->Find(chosen))
        applied = *stored;
    else
    {
        applied.id = 0;
        applied = (*session)->Access().AddRecord(applied);
    }

    std::string problem;
    {
        GDTransaction transaction(stack, makePreferred ? "Select and Make Preferred" : "Select");
        GDItem* docRoot = document.Root();
        ScrapedData* scrapedData = docRoot != nullptr ? ScrapedNodes::ScrapedDataOf(*docRoot) : nullptr;
        if (scrapedData == nullptr)
            return std::unexpected(Error("The project has no scraped data"));
        bool created = false;
        ScraperSystem* scraperSystem = ScrapedNodes::FindOrCreateScraperSystem(document, transaction, *scrapedData, system, created, problem);
        if (scraperSystem == nullptr)
            return std::unexpected(Error(problem));
        // The node of the slot's chain that the slot shows now, else a new one of the record's own type.
        ScraperSystemMedia* node = const_cast<ScraperSystemMedia*>(slot->systemNode);
        if (node != nullptr)
            result.changed = MediaNodeEdit::Apply(transaction, *node, applied, problem);
        else
        {
            node = MediaNodeEdit::CreateSystemNode(document, transaction, *scraperSystem, applied, problem);
            if (node == nullptr)
                return std::unexpected(Error(problem));
            result.nodeCreated = true;
        }
        result.nodeId = node->Id();
        result.changed = result.changed || result.nodeCreated || transaction.Count() > 0;
        if (transaction.Count() > 0)
            transaction.Commit();
    }
    if (!problem.empty())
        result.notes.push_back(problem);
    if (makePreferred)
        if (const MediaRecord* stored = (*session)->Store().GetRecord(applied.id))
            result.pinned = (*session)->Pin(*stored, static_cast<std::int32_t>(static_cast<const SystemMediaSourceConfig*>(slot->config)->MediaType()));
    result.record = applied;
    if (auto saved = (*session)->Save(); !saved)
        result.notes.push_back("The scrape cache could not be saved: " + std::string(saved.error().Message()));
    return result;
}

std::expected<void, Error> MediaSelection::MakePreferred(const std::filesystem::path& cacheRoot, const MediaRecord& record, std::int32_t slotType)
{
    auto session = MediaCacheSession::Open(cacheRoot);
    if (!session)
        return std::unexpected(session.error());
    const MediaRecord* stored = (*session)->Find(record);
    MediaRecord added;
    if (stored == nullptr)
    {
        // A file used in place that the cache does not list yet.
        MediaRecord copy = record;
        copy.id = 0;
        added = (*session)->Access().AddRecord(copy);
        stored = &added;
    }
    if (!(*session)->Pin(*stored, slotType))
        return std::unexpected(Error("The record could not be pinned"));
    return (*session)->Save();
}

std::expected<bool, Error> MediaSelection::SetLocked(GDDocument& document, GDCommandStack& stack, ScraperGameMedia& node, bool locked)
{
    if (node.Locked() == locked)
        return false;
    std::string problem;
    GDTransaction transaction(stack, locked ? "Lock" : "Unlock");
    auto scratch = GDRegistry::Instance().Create<ScraperGameMedia>(CreateMode::New);
    scratch->SetLocked(locked);
    if (!MediaNodeEdit::SetFrom(transaction, node, *scratch, "Locked", problem))
        return std::unexpected(Error(problem));
    transaction.Commit();
    (void)document;
    return true;
}

} // namespace RetroManager
