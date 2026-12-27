#include "Scraper/Media/LocalMedia.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Scraper/GameMediaSourceConfig.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "Data/Scraper/SystemMediaSourceConfig.h"
#include "Path.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Media/MediaCacheSession.h"
#include "Scraper/Media/MediaNodeEdit.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Scraper/Scrape/ImageSizeProbe.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Scraper/Scrape/ScrapedNodes.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

std::string Lower(std::string text)
{
    for (char& c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

std::string SystemIdOf(const RetroSystem& system)
{
    return system.System().empty() ? std::string(system.Name()) : system.System();
}

bool IsInside(const std::filesystem::path& file, const std::filesystem::path& folder)
{
    std::error_code ec;
    const std::string a = Lower(std::filesystem::weakly_canonical(file, ec).generic_string());
    const std::string b = Lower(std::filesystem::weakly_canonical(folder, ec).generic_string());
    return !b.empty() && a.size() > b.size() && a.starts_with(b) && a[b.size()] == '/';
}

// The record of a local file for a game (or, with `system`, for a system) as the cache holds it.
MediaRecord LocalRecord(const LocalImageInfo& info, std::int32_t platform, const std::string& cacheName)
{
    MediaRecord record;
    record.platform = platform;
    record.gameName = CacheString(cacheName);
    record.SetSource(MediaSource::Local);
    record.storageLocation = CacheString(info.file.generic_string());
    record.fileSize = info.size;
    record.imageWidth = info.width;
    record.imageHeight = info.height;
    return record;
}

} // namespace

std::expected<LocalImageInfo, Error> LocalMedia::Inspect(const std::filesystem::path& file, const std::filesystem::path& cacheRoot)
{
    std::error_code ec;
    if (file.empty() || !std::filesystem::is_regular_file(file, ec))
        return std::unexpected(Error("The file does not exist", file));
    LocalImageInfo info;
    info.file = std::filesystem::absolute(file, ec).lexically_normal();
    if (!cacheRoot.empty() && (IsInside(info.file, cacheRoot / ScrapeCachePaths::ScreenScraperFolderName) || IsInside(info.file, cacheRoot / "LaunchBox")))
        return std::unexpected(Error("The file is part of the scrape cache's own data (LaunchBox or ScreenScraperCache), not a picture to use", file));
    info.size = std::filesystem::file_size(info.file, ec);
    std::ifstream in(info.file, std::ios::binary);
    if (!in)
        return std::unexpected(Error("The file cannot be read", file));
    std::string prefix(262144, '\0');
    in.read(prefix.data(), static_cast<std::streamsize>(prefix.size()));
    prefix.resize(static_cast<std::size_t>(in.gcount()));
    if (const auto size = ImageSizeProbe::Probe(prefix))
    {
        info.width = size->width;
        info.height = size->height;
        return info;
    }
    if (Lower(info.file.extension().string()) == ".svg" && Lower(prefix).find("<svg") != std::string::npos)
        return info;
    return std::unexpected(Error("The file is not an image the program can read (PNG, JPEG, GIF, BMP, TGA, WebP or SVG)", file));
}

std::expected<SelectionResult, Error> LocalMedia::UseForGameSlot(GDDocument& document, GDCommandStack& stack, const RetroSystemTable& table, const RetroGame& game,
                                                                 const UniqueId& slotId, const std::filesystem::path& file, bool makePreferred)
{
    auto root = ScrapeServices::ResolveCacheRoot(document);
    auto info = Inspect(file, root ? *root : std::filesystem::path());
    if (!info)
        return std::unexpected(info.error());
    ScrapedSlotResolver resolver(document);
    const ResolvedSlots resolved = resolver.ResolveGame(game, false);
    const ResolvedSlot* slot = ScrapedSlotResolver::Find(resolved, slotId);
    if (slot == nullptr || slot->isSystemSlot)
        return std::unexpected(Error("The slot does not apply to this game"));
    const RetroSystemInfo* system = table.Find(resolved.systemId);
    if (system == nullptr)
        return std::unexpected(Error("The system '" + resolved.systemId + "' is not in the system table"));
    const GameImageMediaType type = static_cast<const GameMediaSourceConfig*>(slot->config)->MediaType();
    MediaRecord record = LocalRecord(*info, system->cacheId, resolved.cacheName);
    record.SetMediaType(type);
    GameMediaTarget target;
    target.document = &document;
    target.stack = &stack;
    target.table = &table;
    target.game = &game;
    target.slotId = slotId;
    target.pinType = static_cast<std::int32_t>(type);
    target.makePreferred = makePreferred;
    target.undoText = "Use Local Image";
    return MediaSelection::ApplyToGame(target, record);
}

std::expected<SelectionResult, Error> LocalMedia::UseForGameNode(GDDocument& document, GDCommandStack& stack, const RetroSystemTable& table, const RetroGame& game,
                                                                 ScraperGameMedia& node, const std::filesystem::path& file, bool makePreferred)
{
    auto root = ScrapeServices::ResolveCacheRoot(document);
    auto info = Inspect(file, root ? *root : std::filesystem::path());
    if (!info)
        return std::unexpected(info.error());
    ScrapedSlotResolver resolver(document);
    const ResolvedSlots resolved = resolver.ResolveGame(game, false);
    const RetroSystemInfo* system = table.Find(resolved.systemId);
    if (system == nullptr)
        return std::unexpected(Error("The system '" + resolved.systemId + "' is not in the system table"));
    MediaRecord record = LocalRecord(*info, system->cacheId, resolved.cacheName);
    record.SetMediaType(node.MediaType());
    GameMediaTarget target;
    target.document = &document;
    target.stack = &stack;
    target.table = &table;
    target.game = &game;
    target.node = &node;
    target.pinType = static_cast<std::int32_t>(node.MediaType());
    target.makePreferred = makePreferred;
    target.undoText = "Use Local Image";
    return MediaSelection::ApplyToGame(target, record);
}

std::expected<SelectionResult, Error> LocalMedia::UseForSystemSlot(GDDocument& document, GDCommandStack& stack, const RetroSystemTable& table,
                                                                   const RetroSystem& system, const UniqueId& slotId, const std::filesystem::path& file,
                                                                   bool makePreferred)
{
    auto root = ScrapeServices::ResolveCacheRoot(document);
    auto info = Inspect(file, root ? *root : std::filesystem::path());
    if (!info)
        return std::unexpected(info.error());
    const RetroSystemInfo* systemInfo = table.Find(SystemIdOf(system));
    if (systemInfo == nullptr)
        return std::unexpected(Error("The system is not in the system table"));
    ScrapedSlotResolver resolver(document);
    const ResolvedSlots resolved = resolver.ResolveSystem(system, false);
    const ResolvedSlot* slot = ScrapedSlotResolver::Find(resolved, slotId);
    if (slot == nullptr || !slot->isSystemSlot)
        return std::unexpected(Error("The slot does not apply to this system"));
    MediaRecord record = LocalRecord(*info, systemInfo->cacheId, std::string());
    record.gameName = CacheString(std::string());
    record.isSystemMedia = true;
    record.SetSystemMediaType(static_cast<const SystemMediaSourceConfig*>(slot->config)->MediaType());
    return MediaSelection::SelectForSystemSlot(document, stack, table, system, slotId, record, makePreferred);
}

std::vector<GameImageMediaType> LocalMedia::MissingGameTypes(const RetroGame& game)
{
    std::set<GameImageMediaType> used;
    const GDDocument* document = game.Document();
    const auto* system = dynamic_cast<const RetroSystem*>(game.Owner());
    const GDItem* root = document != nullptr ? document->Root() : nullptr;
    if (root != nullptr && system != nullptr)
        if (const ScrapedData* scrapedData = ScrapedNodes::ScrapedDataOf(*root))
            if (const ScraperSystem* scraperSystem = ScrapedNodes::FindScraperSystem(*scrapedData, *system))
                if (const ScraperGame* scraperGame = ScrapedNodes::FindScraperGame(*scraperSystem, game.Id()))
                    for (const auto& child : scraperGame->Children())
                        if (const auto* media = dynamic_cast<const ScraperGameMedia*>(child.get()))
                            used.insert(media->MediaType());
    std::vector<GameImageMediaType> missing;
    for (int value = 0; value <= static_cast<int>(GameImageMediaType::Icon); ++value)
        if (!used.contains(static_cast<GameImageMediaType>(value)))
            missing.push_back(static_cast<GameImageMediaType>(value));
    return missing;
}

std::vector<SystemImageMediaType> LocalMedia::MissingSystemTypes(const RetroSystem& system)
{
    std::set<SystemImageMediaType> used;
    const GDDocument* document = system.Document();
    const GDItem* root = document != nullptr ? document->Root() : nullptr;
    if (root != nullptr)
        if (const ScrapedData* scrapedData = ScrapedNodes::ScrapedDataOf(*root))
            if (const ScraperSystem* scraperSystem = ScrapedNodes::FindScraperSystem(*scrapedData, system))
                for (const auto& child : scraperSystem->Children())
                    if (const auto* media = dynamic_cast<const ScraperSystemMedia*>(child.get()))
                        used.insert(media->MediaType());
    std::vector<SystemImageMediaType> missing;
    for (int value = 0; value <= static_cast<int>(SystemImageMediaType::SystemDefault3DCart); ++value)
        if (!used.contains(static_cast<SystemImageMediaType>(value)))
            missing.push_back(static_cast<SystemImageMediaType>(value));
    return missing;
}

UniqueId LocalMedia::OwningSlotFor(const GDDocument& document, const RetroGame& game, GameImageMediaType type)
{
    ScrapedSlotResolver resolver(document);
    const ResolvedSlots resolved = resolver.ResolveGame(game, false);
    UniqueId found;
    int matches = 0;
    for (const ResolvedSlot& slot : resolved.slots)
    {
        if (slot.isMix)
            continue;
        const std::vector<GameImageMediaType> types = ScrapedSlotResolver::GameTypesOf(*static_cast<const GameMediaSourceConfig*>(slot.config));
        if (std::find(types.begin(), types.end(), type) == types.end())
            continue;
        ++matches;
        // A slot that has a node of its own already would get a second one: it is not a free slot.
        found = slot.gameNode == nullptr ? slot.slotId : UniqueId();
    }
    return matches == 1 ? found : UniqueId();
}

std::expected<SelectionResult, Error> LocalMedia::AddGameMedia(GDDocument& document, GDCommandStack& stack, const RetroSystemTable& table, const RetroGame& game,
                                                               GameImageMediaType type, const std::filesystem::path& file, bool makePreferred)
{
    auto root = ScrapeServices::ResolveCacheRoot(document);
    auto info = Inspect(file, root ? *root : std::filesystem::path());
    if (!info)
        return std::unexpected(info.error());
    const std::vector<GameImageMediaType> missing = MissingGameTypes(game);
    if (std::find(missing.begin(), missing.end(), type) == missing.end())
        return std::unexpected(Error("The game already has media of this type"));
    ScrapedSlotResolver resolver(document);
    const ResolvedSlots resolved = resolver.ResolveGame(game, false);
    const RetroSystemInfo* system = table.Find(resolved.systemId);
    if (system == nullptr)
        return std::unexpected(Error("The system '" + resolved.systemId + "' is not in the system table"));
    MediaRecord record = LocalRecord(*info, system->cacheId, resolved.cacheName);
    record.SetMediaType(type);
    GameMediaTarget target;
    target.document = &document;
    target.stack = &stack;
    target.table = &table;
    target.game = &game;
    target.slotId = OwningSlotFor(document, game, type);
    target.pinType = static_cast<std::int32_t>(type);
    target.makePreferred = makePreferred;
    target.undoText = "Add Local Media";
    return MediaSelection::ApplyToGame(target, record);
}

std::expected<SelectionResult, Error> LocalMedia::AddSystemMedia(GDDocument& document, GDCommandStack& stack, const RetroSystemTable& table,
                                                                 const RetroSystem& system, SystemImageMediaType type, const std::filesystem::path& file,
                                                                 bool makePreferred)
{
    auto root = ScrapeServices::ResolveCacheRoot(document);
    if (!root)
        return std::unexpected(root.error());
    auto info = Inspect(file, *root);
    if (!info)
        return std::unexpected(info.error());
    const std::vector<SystemImageMediaType> missing = MissingSystemTypes(system);
    if (std::find(missing.begin(), missing.end(), type) == missing.end())
        return std::unexpected(Error("The system already has media of this type"));
    const RetroSystemInfo* systemInfo = table.Find(SystemIdOf(system));
    if (systemInfo == nullptr)
        return std::unexpected(Error("The system is not in the system table"));
    MediaRecord record = LocalRecord(*info, systemInfo->cacheId, std::string());
    record.isSystemMedia = true;
    record.SetSystemMediaType(type);

    auto session = MediaCacheSession::Open(*root);
    if (!session)
        return std::unexpected(session.error());
    SelectionResult result;
    MediaRecord applied = (*session)->Access().AddRecord(record);
    std::string problem;
    {
        GDTransaction transaction(stack, "Add Local Media");
        GDItem* docRoot = document.Root();
        ScrapedData* scrapedData = docRoot != nullptr ? ScrapedNodes::ScrapedDataOf(*docRoot) : nullptr;
        if (scrapedData == nullptr)
            return std::unexpected(Error("The project has no scraped data"));
        bool created = false;
        ScraperSystem* scraperSystem = ScrapedNodes::FindOrCreateScraperSystem(document, transaction, *scrapedData, system, created, problem);
        if (scraperSystem == nullptr)
            return std::unexpected(Error(problem));
        ScraperSystemMedia* node = MediaNodeEdit::CreateSystemNode(document, transaction, *scraperSystem, applied, problem);
        if (node == nullptr)
            return std::unexpected(Error(problem));
        result.nodeCreated = result.changed = true;
        result.nodeId = node->Id();
        transaction.Commit();
    }
    if (makePreferred)
        if (const MediaRecord* stored = (*session)->Store().GetRecord(applied.id))
            result.pinned = (*session)->Pin(*stored, static_cast<std::int32_t>(type));
    result.record = applied;
    if (auto saved = (*session)->Save(); !saved)
        result.notes.push_back("The scrape cache could not be saved: " + std::string(saved.error().Message()));
    return result;
}

} // namespace RetroManager
