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
#include "Import/ImportSnapshotBuilder.h"
#include "Path.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Pixelcade/PixelcadeIndex.h"
#include "Scraper/Scrape/ScrapeSlotCatalog.h"
#include "Scraper/Media/MediaKinds.h"
#include "Scraper/Scrape/SlotConfigMatch.h"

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
    // The folder sources of the project by id (an image source's ROMs are not read for their size).
    std::unordered_map<UniqueId, std::filesystem::path> folderSources;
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
            // A video or a manual comes from ScreenScraper alone and has no size to search for.
            out.source = MediaKinds::EffectiveSource(out.gameType, out.source);
            if (!MediaKinds::IsPicture(out.gameType))
            {
                out.preferredWidth = 0;
                out.preferredHeight = 0;
            }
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
};

std::filesystem::path FileOf(const Reader& reader, const std::string& systemId, const std::string& location)
{
    if (location.empty())
        return {};
    // A file used in place (a Pixelcade marquee, a local image) needs no cache.
    if (reader.cacheRoot.empty() && !ScrapeCachePaths::IsAbsoluteLocation(location))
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
                                                                   const RetroSystemTable& table, Purpose purpose, const ScrapeCacheNames* cacheNames)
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
    snapshot.pixelcadeFolder = PixelcadeIndex::ResolveFolder(config->PixelcadeMarqueesPath(), snapshot.projectFolder);
    snapshot.maxFileBytes = config->MaxVideoOrManualMegabytes() > 0 ? static_cast<std::uint64_t>(config->MaxVideoOrManualMegabytes()) * 1024ull * 1024ull : 0;
    for (const RegionEnum region : config->RegionPriority())
        if (region != RegionEnum::Any)
            reader.globalRegions.push_back(region);
    snapshot.globalRegionPriority = reader.globalRegions;
    reader.defaultSource = config->DefaultSource();
    reader.configs = ScrapeSlotCatalog::Configs(*config);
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

    for (const ImportSourceInfo& source : ImportSnapshotBuilder::SourcesOf(document))
        if (!source.isImage && !source.location.empty())
            reader.folderSources.emplace(source.id, source.location);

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
            work.pixelcadeId = info->pixelcadeId;
        }

        // The configurations that cover the system, and from them the slots (shared by every game of the system).
        const ScrapeSlotCatalog::SystemSlots slots = ScrapeSlotCatalog::For(reader.configs, tableId);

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
        if (work.known && (purpose == Purpose::Scrape || (purpose == Purpose::Alternatives && !request.slotId.IsNull())))
        {
            std::set<SystemImageMediaType> covered;
            const auto addSystemSlot = [&](const MediaFallback& config, SystemImageMediaType type) {
                // An alternatives run is for one slot, whatever the system already has.
                if (purpose == Purpose::Alternatives)
                {
                    if (config.Id() == request.slotId)
                        work.systemSlots.push_back(reader.SlotOf(config, true));
                    return;
                }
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
            for (const ScrapeSlotCatalog::SystemSlot& slot : slots.systemSlots)
                addSystemSlot(*slot.config, slot.config->MediaType());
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
            if (scrapedGame != nullptr && !scrapedGame->CacheName().empty())
                gameWork.cacheName = scrapedGame->CacheName();
            else if (cacheNames != nullptr)
                gameWork.cacheName = cacheNames->Choose(tableId, game->Name(), work.isArcade);
            else
                gameWork.cacheName = game->Name();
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
            if (const auto source = reader.folderSources.find(game->SourceForRomRef().id); source != reader.folderSources.end())
            {
                gameWork.romSourceFolder = source->second;
                gameWork.romSystemFolder = system->Name();
            }

            if (purpose == Purpose::CacheFill)
            {
                work.games.push_back(std::move(gameWork));
                continue;
            }

            const auto consider = [&](const GameMediaSourceConfig& config) {
                if (purpose == Purpose::Alternatives)
                {
                    // One slot, whatever its node and file are.
                    if (config.Id() == request.slotId)
                        gameWork.slots.push_back(reader.SlotOf(config, false));
                    return;
                }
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
                if (purpose == Purpose::Reevaluate)
                {
                    // Only a slot that has its own unlocked node with a file to reconsider; the others are left to a normal scrape.
                    if (own != nullptr && own->Locked())
                    {
                        ++snapshot.slotsLocked;
                        return;
                    }
                    if (own == nullptr || !FileExists(FileOf(reader, tableId, own->StorageLocation())))
                        return;
                    ScrapeSlot slot = reader.SlotOf(config, false);
                    if (slot.chain.empty() || slot.chain.front().kind != ScrapeCandidate::Kind::GameMedia)
                        return;
                    // Filled by a fallback: a node of another type, or a local file (a static file fallback made it; the user's own choices are locked).
                    // (A Pixelcade marquee from a fallback level counts as filled by a fallback when the primary level is not Pixelcade itself.)
                    const bool fallbackFilled = own->MediaType() != config.MediaType() || own->Source() == MediaSource::Local ||
                                                (own->Source() == MediaSource::Pixelcade && slot.chain.front().source != ImageSource::PixelcadeOnly);
                    if (!fallbackFilled && !slot.chain.front().HasDimensionSearch())
                        return;
                    slot.fallbackFilled = fallbackFilled;
                    slot.staleNodeId = own->Id();
                    slot.current.present = true;
                    slot.current.sourceUrl = own->SourceUrl();
                    slot.current.crc = own->Crc();
                    slot.current.mediaType = static_cast<std::int32_t>(own->MediaType());
                    gameWork.slots.push_back(std::move(slot));
                    return;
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
                        // The user's own choices (a file used in place) are never replaced by the configuration rule; another image fits or does not.
                        // A Pixelcade marquee is also used in place but is not the user's own choice: the configuration judges it like any scraped image.
                        if (ScrapeCachePaths::IsAbsoluteLocation(location) && own->Source() != MediaSource::Pixelcade)
                        {
                            ++snapshot.slotsSatisfied;
                            ++snapshot.slotsOwnFile;
                            return;
                        }
                        const SlotConfigMatch::Result match = SlotConfigMatch::Check(config, reader.defaultSource, own->MediaType(), own->Source());
                        if (match.fits)
                        {
                            ++snapshot.slotsSatisfied;
                            return;
                        }
                        // It has a file, but the configuration no longer allows it: the slot is scraped again; the old image stays when nothing is found.
                        ScrapeSlot slot = reader.SlotOf(config, false);
                        slot.staleNodeId = own->Id();
                        slot.mismatchReason = match.reason;
                        slot.current.present = true;
                        slot.current.sourceUrl = own->SourceUrl();
                        slot.current.crc = own->Crc();
                        slot.current.mediaType = static_cast<std::int32_t>(own->MediaType());
                        ++snapshot.slotsMismatched;
                        gameWork.slots.push_back(std::move(slot));
                        return;
                    }
                    if (ScrapeCachePaths::IsAbsoluteLocation(location) && own->Source() != MediaSource::Pixelcade)
                    {
                        // A file the user referred to: never replaced, never removed. (A Pixelcade marquee whose file is gone is scraped again like a
                        // cache image whose file is gone.)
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
            for (const ScrapeSlotCatalog::GameSlot& slot : slots.gameSlots)
                consider(*slot.config);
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
