#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"

#include <algorithm>
#include <format>
#include <map>
#include <unordered_map>
#include <unordered_set>

#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "Data/Mix/MixGameMediaSource.h"
#include "Data/Mix/MixImage.h"
#include "Data/Mix/MixImageFallback.h"
#include "Data/Mix/MixLayer.h"
#include "Data/Mix/MixSystemMediaSource.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameConfig.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperGameMediaConfig.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemConfig.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "Data/Scraper/ScraperSystemMediaConfig.h"
#include "Data/Scraper/StaticFileFallback.h"
#include "Path.h"
#include "Scraper/Cache/ScrapeCachePaths.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::GDItem;
using GenericData::UniqueId;

namespace
{

template <class T>
const T* FindChild(const GDItem& parent)
{
    for (const auto& child : parent.Children())
        if (const T* found = dynamic_cast<const T*>(child.get()))
            return found;
    return nullptr;
}

std::string FileNameOf(const std::string& romPath)
{
    const std::size_t slash = romPath.find_last_of("/\\");
    return slash == std::string::npos ? romPath : romPath.substr(slash + 1);
}

// Everything the builder reads once, then uses for every system.
struct Reader
{
    const RetroSystemTable* table = nullptr;
    std::filesystem::path cacheRoot;
    std::filesystem::path projectFolder;
    std::vector<RegionEnum> globalRegions;
    ImageSource defaultSource = ImageSource::LaunchBoxFirst;
    std::vector<const ScraperSystemConfig*> configs;
    std::unordered_map<UniqueId, const ScraperSystem*> scrapedSystems;
    std::unordered_map<UniqueId, const ScraperGame*> scrapedGames;
    ScrapeSnapshot* snapshot = nullptr;

    ImageSource EffectiveSource(ImageSource source) const
    {
        if (source == ImageSource::Any)
            source = defaultSource;
        return source == ImageSource::Any ? ImageSource::LaunchBoxFirst : source;
    }

    ScrapeCandidate CandidateOf(const MediaFallback& fallback) const
    {
        ScrapeCandidate candidate;
        candidate.source = EffectiveSource(fallback.Source());
        if (fallback.RegionOverride() != RegionEnum::Any)
            candidate.regionPriority = {fallback.RegionOverride()};
        else
            candidate.regionPriority = globalRegions;
        candidate.preferredWidth = static_cast<int>(fallback.PreferredDimensions().x);
        candidate.preferredHeight = static_cast<int>(fallback.PreferredDimensions().y);
        candidate.dimensionTolerance = fallback.DimensionTolerance();
        candidate.dimensionMatch = fallback.DimensionMatchMode();
        return candidate;
    }

    // The candidate of one item of a chain; false for a class a chain does not hold.
    bool Candidate(const GDItem& item, ScrapeCandidate& out) const
    {
        if (const auto* game = dynamic_cast<const GameMediaSourceConfig*>(&item))
        {
            out = CandidateOf(*game);
            out.kind = ScrapeCandidate::Kind::GameMedia;
            out.gameType = game->MediaType();
            return true;
        }
        if (const auto* system = dynamic_cast<const SystemMediaSourceConfig*>(&item))
        {
            out = CandidateOf(*system);
            out.kind = ScrapeCandidate::Kind::SystemMedia;
            out.systemType = system->MediaType();
            return true;
        }
        if (const auto* file = dynamic_cast<const StaticFileFallback*>(&item))
        {
            out = CandidateOf(*file);
            out.kind = ScrapeCandidate::Kind::StaticFile;
            std::filesystem::path path = GenericData::Path::FromUtf8(file->MediaFile());
            if (path.is_relative() && !path.empty() && !projectFolder.empty())
                path = projectFolder / path;
            out.staticFile = path;
            return true;
        }
        return false;
    }

    ScrapeSlot SlotOf(const MediaFallback& slotConfig, bool isSystem) const
    {
        ScrapeSlot slot;
        slot.slotId = slotConfig.Id();
        slot.slotName = slotConfig.Name();
        slot.isSystemSlot = isSystem;
        ScrapeCandidate candidate;
        if (Candidate(slotConfig, candidate))
            slot.chain.push_back(candidate);
        for (const auto& child : slotConfig.Children())
            if (Candidate(*child, candidate))
                slot.chain.push_back(candidate);
        return slot;
    }

    bool Covers(const ScraperSystemConfig& config, const std::string& systemId) const
    {
        const auto& list = config.SpecificSystems();
        return list.empty() || std::find(list.begin(), list.end(), systemId) != list.end();
    }
};

// The effective source of a layer: its own embedded source, else the one it refers to.
const GDItem* LayerSource(const MixLayer& layer)
{
    for (const auto& child : layer.Children())
        if (dynamic_cast<MixGameMediaSource*>(child.get()) != nullptr || dynamic_cast<MixSystemMediaSource*>(child.get()) != nullptr)
            return child.get();
    return dynamic_cast<const GDItem*>(layer.MediaConfig());
}

template <class SourceT>
void CollectLayerSources(const MixLayer& layer, std::vector<const SourceT*>& out, std::unordered_set<const SourceT*>& seen)
{
    if (const auto* source = dynamic_cast<const SourceT*>(LayerSource(layer)); source != nullptr && seen.insert(source).second)
        out.push_back(source);
    for (const auto& child : layer.Children())
        if (const auto* nested = dynamic_cast<const MixLayer*>(child.get()))
            CollectLayerSources<SourceT>(*nested, out, seen);
}

// Every source of type SourceT the mixes need, level by level (the mix, then each of its fallback layouts).
template <class SourceT>
void CollectMixSources(const ScraperGameConfig& gameConfig, std::vector<const SourceT*>& out, std::unordered_set<const SourceT*>& seen)
{
    for (const auto& child : gameConfig.Children())
    {
        const auto* mixConfig = dynamic_cast<const ScraperGameMixConfig*>(child.get());
        const MixImage* mix = mixConfig != nullptr ? mixConfig->Mix() : nullptr;
        if (mix == nullptr)
            continue;
        std::vector<const GDItem*> levels{mix};
        for (const auto& level : mix->Children())
            if (dynamic_cast<const MixImageFallback*>(level.get()) != nullptr)
                levels.push_back(level.get());
        for (const GDItem* level : levels)
            for (const auto& layer : level->Children())
                if (const auto* mixLayer = dynamic_cast<const MixLayer*>(layer.get()))
                    CollectLayerSources<SourceT>(*mixLayer, out, seen);
    }
}

std::filesystem::path FileOf(const Reader& reader, const std::string& systemId, const std::string& location)
{
    if (location.empty() || reader.cacheRoot.empty())
        return {};
    return ScrapeCachePaths::ResolveStorageLocation(reader.cacheRoot, systemId, location);
}

bool FileExists(const std::filesystem::path& file)
{
    std::error_code ec;
    return !file.empty() && std::filesystem::exists(file, ec);
}

} // namespace

std::expected<ScrapeSnapshot, Error> ScrapeSnapshotBuilder::Build(const GenericData::GDDocument& document, const ScrapeScopeRequest& request,
                                                                   const RetroSystemTable& table, Purpose purpose)
{
    const GDItem* root = document.Root();
    const auto* project = dynamic_cast<const RetroProject*>(root);
    if (project == nullptr)
        return std::unexpected(Error("The document is not a RetroManager project"));
    const GamesData* games = FindChild<GamesData>(*root);
    const RetroSystems* systems = games != nullptr ? FindChild<RetroSystems>(*games) : nullptr;
    const ScraperData* scraper = FindChild<ScraperData>(*root);
    if (systems == nullptr || scraper == nullptr)
        return std::unexpected(Error("The project has no Games or Scraper container"));
    const ScraperConfig* config = FindChild<ScraperConfig>(*scraper);
    const ScrapedData* scraped = FindChild<ScrapedData>(*scraper);
    if (config == nullptr || scraped == nullptr)
        return std::unexpected(Error("The project has no scraper configuration or scraped data"));

    ScrapeSnapshot snapshot;
    snapshot.request = request;
    snapshot.projectFolder = document.Path().parent_path();
    Reader reader;
    reader.table = &table;
    reader.snapshot = &snapshot;
    reader.projectFolder = snapshot.projectFolder;
    if (!project->ScrapeCacheRoot().empty())
    {
        std::filesystem::path cache = GenericData::Path::FromUtf8(project->ScrapeCacheRoot());
        if (cache.is_relative() && !snapshot.projectFolder.empty())
            cache = snapshot.projectFolder / cache;
        snapshot.cacheRoot = cache.lexically_normal();
    }
    reader.cacheRoot = snapshot.cacheRoot;
    for (const RegionEnum region : config->RegionPriority())
        if (region != RegionEnum::Any)
            reader.globalRegions.push_back(region);
    snapshot.globalRegionPriority = reader.globalRegions;
    reader.defaultSource = config->DefaultSource();
    for (const auto& child : config->Children())
        if (const auto* systemConfig = dynamic_cast<const ScraperSystemConfig*>(child.get()))
            reader.configs.push_back(systemConfig);
    for (const auto& child : scraped->Children())
    {
        const auto* scrapedSystem = dynamic_cast<const ScraperSystem*>(child.get());
        if (scrapedSystem == nullptr)
            continue;
        reader.scrapedSystems[scrapedSystem->SystemRef().id] = scrapedSystem;
        for (const auto& gameChild : scrapedSystem->Children())
            if (const auto* scrapedGame = dynamic_cast<const ScraperGame*>(gameChild.get()))
                reader.scrapedGames[scrapedGame->GameRef().id] = scrapedGame;
    }

    const bool systemImagesOnly = request.scope == ScrapeScope::SystemImages;
    const std::unordered_set<UniqueId> wantedGames(request.gameIds.begin(), request.gameIds.end());
    std::unordered_set<UniqueId> foundGames;
    bool foundSystem = request.systemId.empty();

    for (const auto& child : systems->Children())
    {
        const auto* system = dynamic_cast<const RetroSystem*>(child.get());
        if (system == nullptr)
            continue;
        const std::string tableId = system->System().empty() ? system->Name() : system->System();
        switch (request.scope)
        {
        case ScrapeScope::Project:
            if (!system->IsEffectivelyIncluded())
                continue;
            break;
        case ScrapeScope::System:
        case ScrapeScope::SystemImages:
            if (!request.systemId.empty() && tableId != request.systemId && system->Name() != request.systemId)
                continue;
            if (request.systemId.empty() && !system->IsEffectivelyIncluded())
                continue;
            foundSystem = true;
            break;
        case ScrapeScope::Games:
            break;
        }

        ScrapeSystemWork work;
        work.systemId = tableId;
        work.retroSystemId = system->Id();
        const RetroSystemInfo* info = table.Find(tableId);
        work.known = info != nullptr;
        if (info != nullptr)
        {
            work.platform = info->cacheId;
            work.screenScraperId = info->screenScraperId;
            work.launchBoxNames = info->launchBoxNames;
            work.isArcade = info->isArcade;
        }

        // The configurations that cover the system, and from them the slots (shared by every game of the system).
        std::vector<const ScraperGameMediaConfig*> gameSlots;
        std::vector<const MixGameMediaSource*> mixGameSources;
        std::vector<const ScraperSystemMediaConfig*> systemSlots;
        std::vector<const MixSystemMediaSource*> mixSystemSources;
        {
            std::unordered_set<const MixGameMediaSource*> seenGameSources;
            std::unordered_set<const MixSystemMediaSource*> seenSystemSources;
            for (const ScraperSystemConfig* systemConfig : reader.configs)
            {
                if (!reader.Covers(*systemConfig, tableId))
                    continue;
                for (const auto& sub : systemConfig->Children())
                {
                    if (const auto* gameConfig = dynamic_cast<const ScraperGameConfig*>(sub.get()))
                    {
                        for (const auto& slot : gameConfig->Children())
                            if (const auto* gameSlot = dynamic_cast<const ScraperGameMediaConfig*>(slot.get()))
                                gameSlots.push_back(gameSlot);
                        CollectMixSources<MixGameMediaSource>(*gameConfig, mixGameSources, seenGameSources);
                        CollectMixSources<MixSystemMediaSource>(*gameConfig, mixSystemSources, seenSystemSources);
                    }
                    else if (const auto* systemSlot = dynamic_cast<const ScraperSystemMediaConfig*>(sub.get()))
                        systemSlots.push_back(systemSlot);
                }
            }
        }

        const ScraperSystem* scrapedSystem = nullptr;
        if (const auto found = reader.scrapedSystems.find(system->Id()); found != reader.scrapedSystems.end())
            scrapedSystem = found->second;

        // The system's own images: which exist, and which are still to fill (one per media type, real slots first).
        std::map<SystemImageMediaType, const ScraperSystemMedia*> ownSystemMedia;
        if (scrapedSystem != nullptr)
        {
            for (const auto& sub : scrapedSystem->Children())
            {
                const auto* media = dynamic_cast<const ScraperSystemMedia*>(sub.get());
                if (media == nullptr)
                    continue;
                ownSystemMedia.emplace(media->MediaType(), media);
                if (FileExists(FileOf(reader, tableId, media->StorageLocation())))
                    work.existingSystemMedia.insert(media->MediaType());
            }
        }
        if (work.known && purpose == Purpose::Scrape)
        {
            std::set<SystemImageMediaType> covered;
            const auto addSystemSlot = [&](const MediaFallback& config, SystemImageMediaType type) {
                if (!covered.insert(type).second)
                    return;
                ++snapshot.slotsInScope;
                if (work.existingSystemMedia.contains(type))
                {
                    ++snapshot.slotsSatisfied;
                    return;
                }
                ScrapeSlot slot = reader.SlotOf(config, true);
                if (const auto own = ownSystemMedia.find(type); own != ownSystemMedia.end())
                {
                    slot.staleNodeId = own->second->Id();
                    ++snapshot.slotsStale;
                }
                work.systemSlots.push_back(std::move(slot));
            };
            for (const ScraperSystemMediaConfig* slot : systemSlots)
                addSystemSlot(*slot, slot->MediaType());
            for (const MixSystemMediaSource* source : mixSystemSources)
                addSystemSlot(*source, source->MediaType());
        }
        if (systemImagesOnly)
        {
            if (!work.systemSlots.empty())
                snapshot.systems.push_back(std::move(work));
            continue;
        }
        const std::size_t gamesBefore = snapshot.gamesInScope;

        // The games.
        for (const auto& gameChild : system->Children())
        {
            const auto* game = dynamic_cast<const RetroGame*>(gameChild.get());
            if (game == nullptr)
                continue;
            if (request.scope == ScrapeScope::Games)
            {
                if (!wantedGames.contains(game->Id()))
                    continue;
                foundGames.insert(game->Id());
            }
            else if (!game->IsEffectivelyIncluded())
                continue;
            ++snapshot.gamesInScope;
            if (!work.known)
            {
                snapshot.notes.push_back(std::format("{} '{}' is not scraped: the system '{}' is not in the system table", "game", game->Name(), tableId));
                continue;
            }

            const ScraperGame* scrapedGame = nullptr;
            if (const auto found = reader.scrapedGames.find(game->Id()); found != reader.scrapedGames.end())
                scrapedGame = found->second;

            ScrapeGameWork gameWork;
            gameWork.gameId = game->Id();
            gameWork.name = game->Name();
            gameWork.cacheName = scrapedGame != nullptr && !scrapedGame->CacheName().empty() ? scrapedGame->CacheName() : game->Name();
            gameWork.cacheNameIsNew = scrapedGame == nullptr || scrapedGame->CacheName().empty();
            gameWork.romPath = game->RomPath();
            gameWork.romFileName = FileNameOf(game->RomPath());
            gameWork.crc32 = game->Crc32();
            gameWork.md5 = game->Md5();
            gameWork.sha1 = game->Sha1();
            if (game->ScreenScraperId() > 0)
                gameWork.screenScraperGameId = std::to_string(game->ScreenScraperId());
            else if (scrapedGame != nullptr)
                gameWork.screenScraperGameId = scrapedGame->ScreenScraperGameId();
            if (!request.romFolder.empty() && !gameWork.romFileName.empty())
            {
                std::string relative = game->RomPath();
                if (relative.starts_with("./"))
                    relative.erase(0, 2);
                std::error_code ec;
                const auto size = std::filesystem::file_size(request.romFolder / tableId / GenericData::Path::FromUtf8(relative), ec);
                if (!ec)
                    gameWork.romSize = size;
            }

            if (purpose == Purpose::CacheFill)
            {
                work.games.push_back(std::move(gameWork));
                continue;
            }

            const auto consider = [&](const GameMediaSourceConfig& config) {
                ++snapshot.slotsInScope;
                const ScraperGameMedia* own = nullptr;
                if (scrapedGame != nullptr)
                {
                    for (const auto& mediaChild : scrapedGame->Children())
                    {
                        const auto* media = dynamic_cast<const ScraperGameMedia*>(mediaChild.get());
                        if (media != nullptr && media->ConfigRefRef().id == config.Id())
                        {
                            own = media;
                            break;
                        }
                    }
                }
                UniqueId stale;
                if (own != nullptr)
                {
                    if (own->Locked())
                    {
                        ++snapshot.slotsLocked;
                        return;
                    }
                    const std::string& location = own->StorageLocation();
                    if (FileExists(FileOf(reader, tableId, location)))
                    {
                        ++snapshot.slotsSatisfied;
                        return;
                    }
                    if (ScrapeCachePaths::IsAbsoluteLocation(location))
                    {
                        // A file the user referred to: never replaced, never removed.
                        ++snapshot.slotsSatisfied;
                        snapshot.notes.push_back(std::format("the file '{}' that '{}' of '{}' refers to is missing; the reference is left as it is",
                                                              location, config.Name(), game->Name()));
                        return;
                    }
                    stale = own->Id();
                    ++snapshot.slotsStale;
                }
                ScrapeSlot slot = reader.SlotOf(config, false);
                slot.staleNodeId = stale;
                gameWork.slots.push_back(std::move(slot));
            };
            for (const ScraperGameMediaConfig* slot : gameSlots)
                consider(*slot);
            for (const MixGameMediaSource* source : mixGameSources)
                consider(*source);
            if (!gameWork.slots.empty())
                work.games.push_back(std::move(gameWork));
        }
        // A system with no game in the scope gets no system images from a project or system run.
        if (!work.games.empty() || (!work.systemSlots.empty() && snapshot.gamesInScope > gamesBefore))
            snapshot.systems.push_back(std::move(work));
    }

    if (request.scope == ScrapeScope::System && !foundSystem)
        return std::unexpected(Error(std::format("The system '{}' is not in the project", request.systemId)));
    if (request.scope == ScrapeScope::Games && foundGames.size() != wantedGames.size())
        return std::unexpected(Error("A game of the request is not in the project"));
    return snapshot;
}

} // namespace RetroManager
