#include "Scraper/Media/ScrapedSlotResolver.h"

#include <algorithm>
#include <set>

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Mix/MixGameMediaSource.h"
#include "Data/Mix/MixSystemMediaSource.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/GameMediaSourceConfig.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemConfig.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "Data/Scraper/ScraperSystemMediaFallback.h"
#include "Data/Scraper/StaticFileFallback.h"
#include "Data/Scraper/SystemMediaSourceConfig.h"
#include "Path.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Media/MediaTypeNames.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Scraper/Scrape/ScrapedNodes.h"
#include "Scraper/Scrape/SlotConfigMatch.h"

namespace RetroManager
{

using GenericData::GDItem;
using GenericData::UniqueId;

namespace
{

std::string SystemIdOf(const RetroSystem& system)
{
    return system.System().empty() ? std::string(system.Name()) : system.System();
}

// The file of a StaticFileFallback (a relative path is under the project's folder).
std::filesystem::path StaticFileOf(const StaticFileFallback& fallback, const std::filesystem::path& projectFolder)
{
    std::filesystem::path path = GenericData::Path::FromUtf8(fallback.MediaFile());
    if (path.is_relative() && !path.empty() && !projectFolder.empty())
        path = projectFolder / path;
    return path;
}

// What a mix source's label says about what it is: the first mix that uses it, and how many more.
std::string MixSuffix(const std::vector<std::string>& mixNames)
{
    if (mixNames.empty())
        return " (not used by a mix)";
    std::string text = " (input of " + mixNames.front();
    if (mixNames.size() > 1)
        text += " +" + std::to_string(mixNames.size() - 1);
    return text + ")";
}

bool SamePath(const std::filesystem::path& a, const std::string& location)
{
    return !a.empty() && a.lexically_normal() == GenericData::Path::FromUtf8(location).lexically_normal();
}

} // namespace

ScrapedSlotResolver::ScrapedSlotResolver(const GenericData::GDDocument& document, MediaFileCheck* files)
    : m_document(document), m_ownFiles(false), m_files(files != nullptr ? files : &m_ownFiles)
{
}

void ScrapedSlotResolver::Refresh()
{
    m_loaded = false;
    m_systems.clear();
    m_configs.clear();
}

void ScrapedSlotResolver::Load()
{
    if (m_loaded)
        return;
    m_loaded = true;
    m_cacheRoot.clear();
    m_configs.clear();
    if (auto root = ScrapeServices::ResolveCacheRoot(m_document))
        m_cacheRoot = root->lexically_normal();
    const GDItem* docRoot = m_document.Root();
    if (docRoot == nullptr)
        return;
    for (const auto& child : docRoot->Children())
        if (const auto* scraper = dynamic_cast<const ScraperData*>(child.get()))
            for (const auto& inner : scraper->Children())
                if (const auto* config = dynamic_cast<const ScraperConfig*>(inner.get()))
                {
                    m_configs = ScrapeSlotCatalog::Configs(*config);
                    m_defaultSource = config->DefaultSource();
                }
}

ScrapedSlotResolver::SystemInfo& ScrapedSlotResolver::InfoOf(const RetroSystem& system)
{
    Load();
    if (const auto found = m_systems.find(system.Id()); found != m_systems.end())
        return found->second;
    SystemInfo info;
    info.slots = ScrapeSlotCatalog::For(m_configs, SystemIdOf(system));
    if (const GDItem* root = m_document.Root())
        if (const ScrapedData* scrapedData = ScrapedNodes::ScrapedDataOf(*root))
            info.scraped = ScrapedNodes::FindScraperSystem(*scrapedData, system);
    if (info.scraped != nullptr)
        for (const auto& child : info.scraped->Children())
            if (const auto* game = dynamic_cast<const ScraperGame*>(child.get()))
                info.games[game->GameRef().id] = game;
    return m_systems.emplace(system.Id(), std::move(info)).first->second;
}

std::vector<GameImageMediaType> ScrapedSlotResolver::GameTypesOf(const GameMediaSourceConfig& slot)
{
    std::vector<GameImageMediaType> types{slot.MediaType()};
    for (const auto& child : slot.Children())
        if (const auto* fallback = dynamic_cast<const GameMediaSourceConfig*>(child.get()))
            if (std::find(types.begin(), types.end(), fallback->MediaType()) == types.end())
                types.push_back(fallback->MediaType());
    return types;
}

std::vector<SystemImageMediaType> ScrapedSlotResolver::SystemTypesOf(const SystemMediaSourceConfig& slot)
{
    std::vector<SystemImageMediaType> types{slot.MediaType()};
    for (const auto& child : slot.Children())
        if (const auto* fallback = dynamic_cast<const SystemMediaSourceConfig*>(child.get()))
            if (std::find(types.begin(), types.end(), fallback->MediaType()) == types.end())
                types.push_back(fallback->MediaType());
    return types;
}

ResolvedSlot ScrapedSlotResolver::ResolveGameSlot(const ScrapeSlotCatalog::GameSlot& slot, const std::string& systemId, const ScraperGame* scrapedGame,
                                                  const SystemInfo& info, bool full)
{
    const GameMediaSourceConfig& config = *slot.config;
    ResolvedSlot r;
    r.config = &config;
    r.slotId = config.Id();
    r.slotName = std::string(config.Name());
    r.isMix = slot.isMix;
    r.ownerName = slot.ownerName;
    r.mixNames = slot.mixNames;
    r.priority = slot.priority;
    if (full)
        r.gameTypes = GameTypesOf(config);

    if (scrapedGame != nullptr)
        for (const auto& child : scrapedGame->Children())
            if (const auto* node = dynamic_cast<const ScraperGameMedia*>(child.get()); node != nullptr && node->ConfigRefRef().id == r.slotId)
            {
                r.gameNode = node;
                break;
            }
    if (r.gameNode != nullptr)
    {
        r.via = ResolvedSlot::Via::OwnNode;
        r.storageLocation = r.gameNode->StorageLocation();
        r.file = ScrapeCachePaths::ResolveStorageLocation(m_cacheRoot, systemId, r.storageLocation);
        r.resolved = m_files->Exists(r.file);
        r.locked = r.gameNode->Locked();
        r.hasAlternativesFlag = r.gameNode->HasAlternatives();
    }
    else
    {
        // No node: a fallback of another kind may still give the slot an image (the system's own, or a static file).
        for (const auto& child : config.Children())
        {
            if (const auto* system = dynamic_cast<const ScraperSystemMediaFallback*>(child.get()); system != nullptr && info.scraped != nullptr)
            {
                for (const auto& sub : info.scraped->Children())
                    if (const auto* node = dynamic_cast<const ScraperSystemMedia*>(sub.get()); node != nullptr && node->MediaType() == system->MediaType())
                    {
                        const std::filesystem::path file = ScrapeCachePaths::ResolveStorageLocation(m_cacheRoot, systemId, node->StorageLocation());
                        if (m_files->Exists(file))
                        {
                            r.via = ResolvedSlot::Via::SystemImage;
                            r.systemNode = node;
                            r.file = file;
                            r.storageLocation = node->StorageLocation();
                            r.resolved = true;
                        }
                        break;
                    }
            }
            else if (const auto* fixed = dynamic_cast<const StaticFileFallback*>(child.get()))
            {
                const std::filesystem::path file = StaticFileOf(*fixed, m_document.Path().parent_path());
                if (m_files->Exists(file))
                {
                    r.via = ResolvedSlot::Via::StaticFile;
                    r.file = file;
                    r.storageLocation = file.generic_string();
                    r.resolved = true;
                }
            }
            if (r.resolved)
                break;
        }
    }

    if (!full)
        return r;
    r.label = r.slotName;
    // A file used in place is the person's own choice and fits whatever the configuration says; a Pixelcade marquee is used in place but is judged.
    if (r.via == ResolvedSlot::Via::OwnNode && r.resolved && !r.locked &&
        (!ScrapeCachePaths::IsAbsoluteLocation(r.storageLocation) || r.gameNode->Source() == MediaSource::Pixelcade))
    {
        const SlotConfigMatch::Result match = SlotConfigMatch::Check(config, m_defaultSource, r.gameNode->MediaType(), r.gameNode->Source());
        r.fitsConfig = match.fits;
        r.configMismatch = match.reason;
    }
    switch (r.via)
    {
    case ResolvedSlot::Via::OwnNode:
    {
        bool isStatic = false;
        if (r.gameNode->Source() == MediaSource::Local)
            for (const auto& child : config.Children())
                if (const auto* fixed = dynamic_cast<const StaticFileFallback*>(child.get()))
                    isStatic = isStatic || SamePath(StaticFileOf(*fixed, m_document.Path().parent_path()), r.storageLocation);
        if (isStatic)
        {
            r.actualTypeText = "Static Image";
            r.label += " > Static Image";
        }
        else
        {
            r.actualTypeText = MediaTypeNames::Display(r.gameNode->MediaType());
            if (r.gameNode->MediaType() != config.MediaType())
                r.label += " > " + r.actualTypeText;
        }
        if (r.resolved)
            r.sourceText = MediaTypeNames::SourceAndRegion(r.gameNode->Source(), r.gameNode->Region());
        break;
    }
    case ResolvedSlot::Via::SystemImage:
        r.actualTypeText = MediaTypeNames::Display(r.systemNode->MediaType());
        r.label += " > " + r.actualTypeText;
        r.sourceText = MediaTypeNames::SourceAndRegion(r.systemNode->Source(), r.systemNode->Region());
        break;
    case ResolvedSlot::Via::StaticFile:
        r.actualTypeText = "Static Image";
        r.label += " > Static Image";
        r.sourceText = MediaTypeNames::SourceAndRegion(MediaSource::Local, {});
        break;
    case ResolvedSlot::Via::None:
        break;
    }
    if (r.isMix)
    {
        r.label += MixSuffix(r.mixNames);
        r.configClass = std::string(config.GdObjectClassName());
    }
    return r;
}

ResolvedSlot ScrapedSlotResolver::ResolveSystemSlot(const ScrapeSlotCatalog::SystemSlot& slot, const std::string& systemId, const SystemInfo& info, bool full)
{
    const SystemMediaSourceConfig& config = *slot.config;
    ResolvedSlot r;
    r.config = &config;
    r.slotId = config.Id();
    r.slotName = std::string(config.Name());
    r.isSystemSlot = true;
    r.isMix = slot.isMix;
    r.ownerName = slot.ownerName;
    r.mixNames = slot.mixNames;
    if (full)
        r.systemTypes = SystemTypesOf(config);

    const std::vector<SystemImageMediaType> types = SystemTypesOf(config);
    if (info.scraped != nullptr)
        for (const SystemImageMediaType type : types)
        {
            for (const auto& child : info.scraped->Children())
                if (const auto* node = dynamic_cast<const ScraperSystemMedia*>(child.get()); node != nullptr && node->MediaType() == type)
                {
                    // The slot's own type first; a fallback type only fills a slot that has no node of its own type.
                    r.systemNode = node;
                    break;
                }
            if (r.systemNode != nullptr)
                break;
        }
    if (r.systemNode != nullptr)
    {
        r.via = ResolvedSlot::Via::OwnNode;
        r.storageLocation = r.systemNode->StorageLocation();
        r.file = ScrapeCachePaths::ResolveStorageLocation(m_cacheRoot, systemId, r.storageLocation);
        r.resolved = m_files->Exists(r.file);
    }
    else
    {
        for (const auto& child : config.Children())
            if (const auto* fixed = dynamic_cast<const StaticFileFallback*>(child.get()))
            {
                const std::filesystem::path file = StaticFileOf(*fixed, m_document.Path().parent_path());
                if (m_files->Exists(file))
                {
                    r.via = ResolvedSlot::Via::StaticFile;
                    r.file = file;
                    r.storageLocation = file.generic_string();
                    r.resolved = true;
                    break;
                }
            }
    }
    if (!full)
        return r;
    r.label = r.slotName;
    if (r.via == ResolvedSlot::Via::OwnNode)
    {
        r.actualTypeText = MediaTypeNames::Display(r.systemNode->MediaType());
        if (r.systemNode->MediaType() != config.MediaType())
            r.label += " > " + r.actualTypeText;
        if (r.resolved)
            r.sourceText = MediaTypeNames::SourceAndRegion(r.systemNode->Source(), r.systemNode->Region());
    }
    else if (r.via == ResolvedSlot::Via::StaticFile)
    {
        r.actualTypeText = "Static Image";
        r.label += " > Static Image";
        r.sourceText = MediaTypeNames::SourceAndRegion(MediaSource::Local, {});
    }
    if (r.isMix)
    {
        r.label += MixSuffix(r.mixNames);
        r.configClass = std::string(config.GdObjectClassName());
    }
    return r;
}

void ScrapedSlotResolver::Qualify(std::vector<ResolvedSlot>& slots)
{
    for (std::size_t i = 0; i < slots.size(); ++i)
    {
        std::set<std::string> owners;
        std::size_t same = 0;
        for (const ResolvedSlot& other : slots)
            if (other.label == slots[i].label)
            {
                ++same;
                owners.insert(other.ownerName);
            }
        // Two equal labels from more than one configuration: tell them apart by the configuration.
        if (same > 1 && owners.size() > 1)
            slots[i].label += " [" + slots[i].ownerName + "]";
    }
}

ResolvedSlots ScrapedSlotResolver::ResolveGame(const RetroGame& game, bool full)
{
    ResolvedSlots resolved;
    const auto* system = dynamic_cast<const RetroSystem*>(game.Owner());
    if (system == nullptr)
        return resolved;
    SystemInfo& info = InfoOf(*system);
    resolved.systemId = SystemIdOf(*system);
    resolved.cacheRoot = m_cacheRoot;
    resolved.defaultSource = m_defaultSource;
    const ScraperGame* scrapedGame = nullptr;
    if (const auto found = info.games.find(game.Id()); found != info.games.end())
        scrapedGame = found->second;
    resolved.cacheName = scrapedGame != nullptr && !scrapedGame->CacheName().empty() ? scrapedGame->CacheName() : std::string(game.Name());

    resolved.slots.reserve(info.slots.gameSlots.size());
    for (const ScrapeSlotCatalog::GameSlot& slot : info.slots.gameSlots)
        resolved.slots.push_back(ResolveGameSlot(slot, resolved.systemId, scrapedGame, info, full));
    if (!full)
        return resolved;
    Qualify(resolved.slots);

    // The nodes no applicable slot owns.
    if (scrapedGame != nullptr)
    {
        std::set<UniqueId> slotIds;
        for (const ResolvedSlot& slot : resolved.slots)
            slotIds.insert(slot.slotId);
        for (const auto& child : scrapedGame->Children())
        {
            const auto* node = dynamic_cast<const ScraperGameMedia*>(child.get());
            if (node == nullptr || (!node->ConfigRefRef().id.IsNull() && slotIds.contains(node->ConfigRefRef().id)))
                continue;
            ResolvedOrphan orphan;
            orphan.gameNode = node;
            orphan.file = ScrapeCachePaths::ResolveStorageLocation(m_cacheRoot, resolved.systemId, node->StorageLocation());
            orphan.exists = m_files->Exists(orphan.file);
            orphan.typeText = MediaTypeNames::Display(node->MediaType());
            orphan.sourceText = orphan.exists ? MediaTypeNames::SourceAndRegion(node->Source(), node->Region()) : std::string();
            orphan.locked = node->Locked();
            resolved.orphans.push_back(std::move(orphan));
        }
    }
    return resolved;
}

ResolvedSlots ScrapedSlotResolver::ResolveSystem(const RetroSystem& system, bool full)
{
    ResolvedSlots resolved;
    SystemInfo& info = InfoOf(system);
    resolved.systemId = SystemIdOf(system);
    resolved.cacheRoot = m_cacheRoot;
    for (const ScrapeSlotCatalog::SystemSlot& slot : info.slots.systemSlots)
        resolved.slots.push_back(ResolveSystemSlot(slot, resolved.systemId, info, full));
    if (!full)
        return resolved;
    Qualify(resolved.slots);
    if (info.scraped != nullptr)
    {
        std::set<SystemImageMediaType> owned;
        for (const ResolvedSlot& slot : resolved.slots)
            owned.insert(slot.systemTypes.begin(), slot.systemTypes.end());
        for (const auto& child : info.scraped->Children())
        {
            const auto* node = dynamic_cast<const ScraperSystemMedia*>(child.get());
            if (node == nullptr || owned.contains(node->MediaType()))
                continue;
            ResolvedOrphan orphan;
            orphan.systemNode = node;
            orphan.file = ScrapeCachePaths::ResolveStorageLocation(m_cacheRoot, resolved.systemId, node->StorageLocation());
            orphan.exists = m_files->Exists(orphan.file);
            orphan.typeText = MediaTypeNames::Display(node->MediaType());
            orphan.sourceText = orphan.exists ? MediaTypeNames::SourceAndRegion(node->Source(), node->Region()) : std::string();
            resolved.orphans.push_back(std::move(orphan));
        }
    }
    return resolved;
}

ResolvedSlot ScrapedSlotResolver::ResolveGameSource(const RetroGame& game, const GameMediaSourceConfig& source)
{
    const auto* system = dynamic_cast<const RetroSystem*>(game.Owner());
    if (system == nullptr)
        return {};
    SystemInfo& info = InfoOf(*system);
    const std::string systemId = SystemIdOf(*system);
    const ScraperGame* scrapedGame = nullptr;
    if (const auto found = info.games.find(game.Id()); found != info.games.end())
        scrapedGame = found->second;
    for (const ScrapeSlotCatalog::GameSlot& slot : info.slots.gameSlots)
        if (slot.config == &source)
            return ResolveGameSlot(slot, systemId, scrapedGame, info, false);
    ScrapeSlotCatalog::GameSlot own;
    own.config = &source;
    own.isMix = dynamic_cast<const MixGameMediaSource*>(&source) != nullptr;
    return ResolveGameSlot(own, systemId, scrapedGame, info, false);
}

ResolvedSlot ScrapedSlotResolver::ResolveSystemSource(const RetroSystem& system, const SystemMediaSourceConfig& source)
{
    SystemInfo& info = InfoOf(system);
    const std::string systemId = SystemIdOf(system);
    for (const ScrapeSlotCatalog::SystemSlot& slot : info.slots.systemSlots)
        if (slot.config == &source)
            return ResolveSystemSlot(slot, systemId, info, false);
    ScrapeSlotCatalog::SystemSlot own;
    own.config = &source;
    own.isMix = dynamic_cast<const MixSystemMediaSource*>(&source) != nullptr;
    return ResolveSystemSlot(own, systemId, info, false);
}

const std::vector<const ScraperGameMixConfig*>& ScrapedSlotResolver::MixConfigsOf(const RetroSystem& system)
{
    return InfoOf(system).slots.mixConfigs;
}

const ScraperGame* ScrapedSlotResolver::ScrapedGameOf(const RetroGame& game)
{
    const auto* system = dynamic_cast<const RetroSystem*>(game.Owner());
    if (system == nullptr)
        return nullptr;
    const SystemInfo& info = InfoOf(*system);
    const auto found = info.games.find(game.Id());
    return found != info.games.end() ? found->second : nullptr;
}

std::optional<MediaPriority> ScrapedSlotResolver::MissingPriority(const RetroGame& game)
{
    const ResolvedSlots resolved = ResolveGame(game, false);
    std::optional<MediaPriority> worst;
    for (const ResolvedSlot& slot : resolved.slots)
        if (!slot.isMix && !slot.resolved && (!worst || static_cast<int>(slot.priority) > static_cast<int>(*worst)))
            worst = slot.priority;
    return worst;
}

const ResolvedSlot* ScrapedSlotResolver::Find(const ResolvedSlots& resolved, const UniqueId& slotId)
{
    for (const ResolvedSlot& slot : resolved.slots)
        if (slot.slotId == slotId)
            return &slot;
    return nullptr;
}

} // namespace RetroManager
