#include "Scraper/Scrape/ScrapeSlotProcessor.h"

#include <algorithm>
#include <format>
#include <fstream>
#include <set>

#include "Browser/BrowserFormat.h"
#include "Scraper/Cache/CacheEnumNames.h"
#include "Scraper/Cache/CacheFileIo.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/LaunchBox/LaunchBoxNameKey.h"
#include "Scraper/Media/MediaKinds.h"
#include "Scraper/Pixelcade/PixelcadeMatcher.h"
#include "Scraper/Scrape/ImageSizeProbe.h"
#include "Scraper/Scrape/ScrapeDimensionRanker.h"
#include "Scraper/Scrape/ScrapeSourceOrder.h"
#include "Scraper/Scrape/SlotConfigMatch.h"
#include "Scraper/ScreenScraper/ScreenScraperSystemMap.h"

namespace RetroManager
{

namespace
{

// An empty text is stored as a null string, as the real cache has it.
CacheString Str(const std::string& text)
{
    return text.empty() ? CacheString() : CacheString(text);
}

std::string SourceLabel(MediaSource source)
{
    return source == MediaSource::ScreenScraper ? "ScreenScraper" : source == MediaSource::Pixelcade ? "Pixelcade" : "LaunchBox";
}

// The failure texts of the Pixelcade source that are answers (see IsDefinitiveFailure).
constexpr const char* PixelcadeNoId = "Pixelcade has no id for this system";
constexpr const char* PixelcadeNoMarquee = "Pixelcade has no marquee for this game";
constexpr const char* PixelcadeNoConfidentMatch = "Pixelcade has no confident match for this game (the closest is listed for review)";
constexpr const char* PixelcadeNoSystemImages = "Pixelcade has no images of systems";

// The size of an image file from its first bytes; false when it is not one the program can read.
bool ProbeFile(const std::filesystem::path& file, std::uint64_t& size, int& width, int& height)
{
    std::error_code ec;
    size = std::filesystem::file_size(file, ec);
    std::ifstream in(file, std::ios::binary);
    if (ec || !in)
        return false;
    std::string prefix(262144, '\0');
    in.read(prefix.data(), static_cast<std::streamsize>(prefix.size()));
    prefix.resize(static_cast<std::size_t>(in.gcount()));
    const auto probed = ImageSizeProbe::Probe(prefix);
    if (!probed)
        return true;
    width = probed->width;
    height = probed->height;
    return true;
}

bool EqualsIgnoreCase(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    return true;
}

// The entries in the order of the old tool: the regions of the (effective) priority in turn, then every other entry in its own order.
std::vector<const ScreenScraperMediaEntry*> OrderByRegion(const std::vector<const ScreenScraperMediaEntry*>& matches, const std::vector<RegionEnum>& priority)
{
    std::vector<bool> used(matches.size(), false);
    std::vector<const ScreenScraperMediaEntry*> ordered;
    for (const RegionEnum region : ScreenScraperSystemMap::EffectiveRegionOrder(priority))
    {
        const std::string_view code = ScreenScraperSystemMap::RegionCode(region);
        for (std::size_t i = 0; i < matches.size(); ++i)
            if (!used[i] && EqualsIgnoreCase(matches[i]->region, code))
            {
                ordered.push_back(matches[i]);
                used[i] = true;
            }
    }
    for (std::size_t i = 0; i < matches.size(); ++i)
        if (!used[i])
            ordered.push_back(matches[i]);
    return ordered;
}

// A failure text that is an answer, not a failed question: the source cannot supply an image for this game or system. Everything else a source
// reports (an error, switched off, no data, a failed download) means it could not be asked.
bool IsDefinitiveFailure(const std::string& text)
{
    return text == "ScreenScraper has no id for this system" || text.starts_with("Pixelcade has no ");
}

std::string Joined(const std::vector<std::string>& texts)
{
    std::string joined;
    for (const std::string& text : texts)
        joined += (joined.empty() ? "" : "; ") + text;
    return joined;
}

} // namespace

ScrapeSlotProcessor::ScrapeSlotProcessor(const Services& services) : m_services(services) {}

void ScrapeSlotProcessor::NoteFailure(std::vector<std::string>& failures, const std::string& text) const
{
    if (std::find(failures.begin(), failures.end(), text) == failures.end())
        failures.push_back(text);
}

ScrapeSlotResult ScrapeSlotProcessor::NewResult(const GameContext& context) const
{
    ScrapeSlotResult result;
    result.systemId = context.system->systemId;
    if (context.game != nullptr)
    {
        result.gameId = context.game->gameId;
        result.gameName = context.game->name;
        result.cacheName = context.game->cacheName;
        result.cacheNameIsNew = context.game->cacheNameIsNew;
    }
    result.slotId = context.slot->slotId;
    result.slotName = context.slot->slotName;
    result.staleNodeId = context.slot->staleNodeId;
    result.mismatchReason = context.slot->mismatchReason;
    result.isSystemSlot = context.slot->isSystemSlot;
    if (!context.slot->chain.empty())
    {
        const ScrapeCandidate& first = context.slot->chain.front();
        result.typeName = first.kind == ScrapeCandidate::Kind::SystemMedia ? CacheEnumNames::SystemMediaType(static_cast<std::int32_t>(first.systemType))
                                                                           : CacheEnumNames::GameMediaType(static_cast<std::int32_t>(first.gameType));
    }
    return result;
}

void ScrapeSlotProcessor::LearnId(const GameContext& context, const ScreenScraperAnswer& answer) const
{
    if (!answer.found || answer.gameId.empty() || !context.game->screenScraperGameId.empty())
        return;
    ScrapeLearnedGameId learned;
    learned.gameId = context.game->gameId;
    learned.systemId = context.system->systemId;
    learned.gameName = context.game->name;
    learned.cacheName = context.game->cacheName;
    learned.cacheNameIsNew = context.game->cacheNameIsNew;
    learned.screenScraperGameId = answer.gameId;
    m_services.state->LearnGameId(learned);
}

MediaRecord ScrapeSlotProcessor::NewRecord(const GameContext& context, const ScrapeCandidate& candidate, const Pick& pick) const
{
    MediaRecord record;
    record.platform = context.system->platform;
    record.gameName = CacheString(context.game->cacheName);
    record.SetMediaType(candidate.gameType);
    record.SetSource(pick.source);
    record.sourceUrl = Str(pick.source == MediaSource::LaunchBox ? pick.url : std::string());
    record.crc = Str(pick.crc);
    record.md5 = Str(pick.md5);
    record.sha1 = Str(pick.sha1);
    record.region = Str(pick.region);
    record.imageWidth = pick.width;
    record.imageHeight = pick.height;
    return record;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// The sources' candidates

void ScrapeSlotProcessor::GatherLaunchBox(const GameContext& context, const ScrapeCandidate& candidate, bool ranked, std::vector<Pick>& picks,
                                          std::vector<std::string>& failures)
{
    if (m_services.launchBox == nullptr)
    {
        NoteFailure(failures, "LaunchBox is not available (no image index)");
        return;
    }
    LaunchBoxRequest request;
    request.platformNames = context.system->launchBoxNames;
    request.isArcade = context.system->isArcade;
    request.gameName = context.game->name;
    request.romBaseName = LaunchBoxNameKey::RomBaseName(context.game->romPath);
    request.mediaType = candidate.gameType;
    request.regionPriority = candidate.regionPriority;
    for (const LaunchBoxCandidate& found : ranked ? m_services.launchBox->Ranked(request) : m_services.launchBox->ResolveAll(request))
    {
        Pick pick;
        pick.source = MediaSource::LaunchBox;
        pick.url = found.url;
        pick.crc = found.crc;
        pick.region = found.region;
        picks.push_back(std::move(pick));
    }
}

void ScrapeSlotProcessor::GatherScreenScraper(const GameContext& context, const ScrapeCandidate& candidate, std::vector<Pick>& picks,
                                              std::vector<std::string>& failures)
{
    if (m_services.catalog == nullptr || m_services.screenScraper == nullptr)
    {
        NoteFailure(failures, "ScreenScraper is not available");
        return;
    }
    if (!m_services.state->ScreenScraperEnabled())
    {
        NoteFailure(failures, "ScreenScraper is off for this run: " + m_services.state->ScreenScraperOffReason());
        return;
    }
    if (context.system->screenScraperId <= 0 && context.game->screenScraperGameId.empty())
    {
        NoteFailure(failures, "ScreenScraper has no id for this system");
        return;
    }
    auto answer = m_services.catalog->Get(*context.system, *context.game);
    if (!answer)
    {
        if (answer.error().error != ScreenScraperError::Cancelled)
            NoteFailure(failures, "ScreenScraper: " + answer.error().text);
        return;
    }
    const ScreenScraperAnswer& info = **answer;
    LearnId(context, info);
    if (!info.found)
        return;

    // Type-major, then region priority; entries of other regions after those.
    const std::string systemId = !info.systemId.empty() ? info.systemId : std::to_string(context.system->screenScraperId);
    for (const std::string_view wantedType : ScreenScraperSystemMap::TypeStringsForGameMedia(candidate.gameType))
    {
        std::vector<const ScreenScraperMediaEntry*> matches;
        for (const ScreenScraperMediaEntry& media : info.medias)
            if (media.parent == "jeu" && media.type == wantedType)
                matches.push_back(&media);
        for (const ScreenScraperMediaEntry* media : OrderByRegion(matches, candidate.regionPriority))
        {
            Pick pick;
            pick.source = MediaSource::ScreenScraper;
            pick.crc = media->crc;
            pick.md5 = media->md5;
            pick.sha1 = media->sha1;
            pick.region = media->region;
            pick.typeString = media->type;
            pick.support = media->support;
            pick.format = media->format;
            pick.size = media->size;
            pick.screenScraperSystemId = systemId;
            pick.screenScraperGameId = info.gameId;
            picks.push_back(std::move(pick));
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// Taking a pick

ScrapeSlotProcessor::Step ScrapeSlotProcessor::TryPick(const GameContext& context, const ScrapeCandidate& candidate, const Pick& pick, Found& found,
                                                       std::vector<std::string>& failures)
{
    ScrapeRunState& state = *m_services.state;
    ScrapeCacheAccess& cache = *m_services.cache;
    if (state.Cancelled())
        return Step::Cancelled;
    const std::int32_t mediaType = static_cast<std::int32_t>(candidate.gameType);
    const std::string typeName = CacheEnumNames::GameMediaType(mediaType);
    const std::string folder = ScrapeCachePaths::FsSafe(context.game->cacheName);

    // Already in the cache (same URL or same CRC on this platform)?
    if (!pick.url.empty() || !pick.crc.empty())
    {
        int removed = 0;
        std::vector<std::string> notes;
        std::optional<MediaRecord> hit = cache.FindOwnHit(pick.url, pick.crc, context.system->platform, context.game->cacheName, mediaType, context.system->systemId);
        if (!hit)
            hit = cache.FindHit(pick.url, pick.crc, context.system->platform, context.system->systemId, removed, notes);
        state.CountStaleRemoved(removed);
        for (const std::string& note : notes)
            state.Note(note);
        if (hit)
        {
            if (!hit->isSystemMedia && hit->gameName.text == context.game->cacheName && hit->mediaType == mediaType)
            {
                found.outcome = ScrapeOutcome::FromCache;
                found.record = *hit;
                found.hasRecord = true;
                return Step::Found;
            }
            // The image is the file of another game or type: this game gets a copy in its own folder, with its own record.
            const std::filesystem::path from = ScrapeCachePaths::ResolveStorageLocation(cache.CacheRoot(), context.system->systemId, hit->storageLocation.text);
            const bool isFile = MediaKinds::IsFile(candidate.gameType);
            if (isFile && CopyHitFile(context, candidate, *hit, from, found))
                return Step::Found;
            // A video or manual is copied above, never read into memory.
            auto bytes = isFile ? std::expected<std::string, GenericData::Error>(std::unexpected(GenericData::Error("a file is copied, not read"))) : CacheFileIo::ReadAll(from);
            if (bytes)
            {
                const std::string extension = from.has_extension() ? from.extension().string().substr(1) : std::string("png");
                const std::string location = cache.ReserveLocation(context.system->systemId, folder, typeName, extension);
                if (!location.empty())
                {
                    if (cache.WriteReserved(context.system->systemId, location, *bytes))
                    {
                        state.CountFileWritten();
                        MediaRecord copy = *hit;
                        copy.id = 0;
                        copy.gameName = CacheString(context.game->cacheName);
                        copy.SetMediaType(candidate.gameType);
                        copy.isSystemMedia = false;
                        copy.systemMediaType = 0;
                        copy.storageLocation = CacheString(location);
                        copy.preferredForTypes.clear();
                        copy.preferredForSystemTypes.clear();
                        found.record = cache.AddRecord(copy);
                        state.CountNewRecord();
                        found.outcome = ScrapeOutcome::FromCache;
                        found.hasRecord = true;
                        found.created = true;
                        return Step::Found;
                    }
                    cache.Release(context.system->systemId, location);
                }
            }
            // The copy failed: the image is downloaded again below.
        }
    }

    // Download it.
    if (MediaKinds::IsFile(candidate.gameType))
        return DownloadFile(context, candidate, pick, found, failures);
    std::string url;
    std::string format;
    std::string urlForExtension;
    if (pick.source == MediaSource::ScreenScraper)
    {
        if (m_services.screenScraper == nullptr)
            return Step::Missing;
        url = m_services.screenScraper->BuildGameMediaUrl(pick.screenScraperSystemId, pick.screenScraperGameId, pick.typeString, pick.region, pick.support);
        format = pick.format;
    }
    else
    {
        url = pick.url;
        urlForExtension = pick.url;
    }
    auto image = m_services.downloader->Fetch(pick.source, url, format, urlForExtension);
    if (!image)
    {
        if (image.error().cancelled)
            return Step::Cancelled;
        if (!image.error().noMedia)
            NoteFailure(failures, SourceLabel(pick.source) + ": " + image.error().text);
        return Step::Missing;
    }
    const std::string location = cache.ReserveLocation(context.system->systemId, folder, typeName, image->extension);
    if (location.empty())
    {
        NoteFailure(failures, "the cache folder of the game cannot be written");
        return Step::Missing;
    }
    if (auto written = cache.WriteReserved(context.system->systemId, location, image->bytes); !written)
    {
        cache.Release(context.system->systemId, location);
        NoteFailure(failures, "the image cannot be written to the cache: " + std::string(written.error().Message()));
        return Step::Missing;
    }
    state.CountFileWritten();
    Pick sized = pick;
    sized.width = image->width;
    sized.height = image->height;
    MediaRecord record = NewRecord(context, candidate, sized);
    record.storageLocation = CacheString(location);
    record.fileSize = image->bytes.size();
    found.record = cache.AddRecord(record);
    state.CountNewRecord();
    found.outcome = ScrapeOutcome::Downloaded;
    found.hasRecord = true;
    found.created = true;
    return Step::Found;
}

bool ScrapeSlotProcessor::CopyHitFile(const GameContext& context, const ScrapeCandidate& candidate, const MediaRecord& hit, const std::filesystem::path& from,
                                      Found& found)
{
    ScrapeCacheAccess& cache = *m_services.cache;
    const std::string typeName = CacheEnumNames::GameMediaType(static_cast<std::int32_t>(candidate.gameType));
    const std::string extension = from.has_extension() ? from.extension().string().substr(1) : std::string(MediaKinds::DefaultExtension(candidate.gameType));
    const std::string location = cache.ReserveLocation(context.system->systemId, ScrapeCachePaths::FsSafe(context.game->cacheName), typeName, extension);
    if (location.empty())
        return false;
    std::error_code ec;
    std::filesystem::copy_file(from, cache.FileOf(context.system->systemId, location), std::filesystem::copy_options::overwrite_existing, ec);
    if (ec)
    {
        cache.Release(context.system->systemId, location);
        return false;
    }
    m_services.state->CountFileWritten();
    MediaRecord copy = hit;
    copy.id = 0;
    copy.gameName = CacheString(context.game->cacheName);
    copy.SetMediaType(candidate.gameType);
    copy.isSystemMedia = false;
    copy.systemMediaType = 0;
    copy.storageLocation = CacheString(location);
    copy.preferredForTypes.clear();
    copy.preferredForSystemTypes.clear();
    found.record = cache.AddRecord(copy);
    m_services.state->CountNewRecord();
    found.outcome = ScrapeOutcome::FromCache;
    found.hasRecord = true;
    found.created = true;
    return true;
}

ScrapeSlotProcessor::Step ScrapeSlotProcessor::DownloadFile(const GameContext& context, const ScrapeCandidate& candidate, const Pick& pick, Found& found,
                                                            std::vector<std::string>& failures)
{
    ScrapeRunState& state = *m_services.state;
    ScrapeCacheAccess& cache = *m_services.cache;
    // Only ScreenScraper has videos and manuals.
    if (pick.source != MediaSource::ScreenScraper || m_services.screenScraper == nullptr)
        return Step::Missing;
    const MediaKind kind = MediaKinds::Of(candidate.gameType);
    const std::string_view what = kind == MediaKind::Video ? "video" : "manual";
    const std::uint64_t limit = m_services.maxFileBytes;
    const auto overLimit = [&](std::uint64_t size) {
        state.CountFileOverLimit();
        state.Note(std::format("{} of '{}' {}is larger than the limit of {} set in the scraper configuration and was not downloaded", what, context.game->name,
                               size != 0 ? "(" + BrowserFormat::Size(size) + ") " : std::string(), BrowserFormat::Size(limit)));
        return Step::Missing;
    };
    // The answer states the size: a file that is too large is never asked for.
    if (limit != 0 && pick.size > limit)
        return overLimit(pick.size);

    const std::string typeName = CacheEnumNames::GameMediaType(static_cast<std::int32_t>(candidate.gameType));
    std::string extension = ScrapeCachePaths::FileExtension(pick.format, {});
    if (pick.format.empty() || !MediaKinds::AllowsExtension(candidate.gameType, extension))
        extension = std::string(MediaKinds::DefaultExtension(candidate.gameType));
    const std::string location = cache.ReserveLocation(context.system->systemId, ScrapeCachePaths::FsSafe(context.game->cacheName), typeName, extension);
    if (location.empty())
    {
        NoteFailure(failures, "the cache folder of the game cannot be written");
        return Step::Missing;
    }
    const std::string url = m_services.screenScraper->BuildGameMediaUrl(pick.screenScraperSystemId, pick.screenScraperGameId, pick.typeString, pick.region, pick.support);
    auto fetched = m_services.downloader->FetchFile(MediaSource::ScreenScraper, url, cache.FileOf(context.system->systemId, location), candidate.gameType, limit);
    if (!fetched)
    {
        cache.Release(context.system->systemId, location);
        if (fetched.error().cancelled)
            return Step::Cancelled;
        if (fetched.error().overLimit)
            return overLimit(0);
        if (!fetched.error().noMedia)
            NoteFailure(failures, "ScreenScraper: " + fetched.error().text);
        return Step::Missing;
    }
    state.CountFileWritten();
    MediaRecord record = NewRecord(context, candidate, pick);
    record.storageLocation = CacheString(location);
    record.fileSize = fetched->size;
    found.record = cache.AddRecord(record);
    state.CountNewRecord();
    found.outcome = ScrapeOutcome::Downloaded;
    found.hasRecord = true;
    found.created = true;
    return Step::Found;
}

ScrapeSlotProcessor::Step ScrapeSlotProcessor::TryPicks(const GameContext& context, const ScrapeCandidate& candidate, const std::vector<Pick>& picks,
                                                        Found& found, std::vector<std::string>& failures)
{
    int tried = 0;
    for (const Pick& pick : picks)
    {
        if (tried++ >= m_services.options.maxCandidatesPerSource)
            break;
        const Step step = TryPick(context, candidate, pick, found, failures);
        if (step != Step::Missing)
            return step;
        if (pick.source == MediaSource::ScreenScraper && !m_services.state->ScreenScraperEnabled())
            break;
    }
    return Step::Missing;
}

ScrapeSlotProcessor::Step ScrapeSlotProcessor::RankedPicks(const GameContext& context, const ScrapeCandidate& candidate, bool peek, std::vector<Pick>& picks,
                                                           std::vector<std::size_t>& order, std::vector<std::string>& failures)
{
    ScrapeRunState& state = *m_services.state;
    ScrapeCacheAccess& cache = *m_services.cache;
    for (const MediaSource source : ScrapeSourceOrder::ForDimensionSearch(candidate.source))
    {
        if (source == MediaSource::LaunchBox)
            GatherLaunchBox(context, candidate, false, picks, failures);
        else
            GatherScreenScraper(context, candidate, picks, failures);
    }
    if (static_cast<int>(picks.size()) > m_services.options.maxDimensionCandidates)
        picks.resize(static_cast<std::size_t>(m_services.options.maxDimensionCandidates));
    if (picks.empty())
        return Step::Missing;

    // Sizes: from the cache, else (when asked) from the first bytes of the image (what was peeked is remembered as a peeked-only record).
    for (Pick& pick : picks)
    {
        if (state.Cancelled())
            return Step::Cancelled;
        if (const auto known = cache.FindKnownSize(pick.url, pick.crc, context.system->platform))
        {
            pick.width = known->first;
            pick.height = known->second;
            continue;
        }
        if (!peek)
            continue;
        std::string url;
        if (pick.source == MediaSource::ScreenScraper)
        {
            if (m_services.screenScraper == nullptr || !state.ScreenScraperEnabled())
                continue;
            url = m_services.screenScraper->BuildGameMediaUrl(pick.screenScraperSystemId, pick.screenScraperGameId, pick.typeString, pick.region, pick.support);
        }
        else
            url = pick.url;
        const auto size = m_services.downloader->Peek(pick.source, url);
        if (state.Cancelled())
            return Step::Cancelled;
        if (!size)
            continue;
        pick.width = size->width;
        pick.height = size->height;
        if (!pick.url.empty() || !pick.crc.empty())
            cache.AddPeeked(NewRecord(context, candidate, pick));
    }

    std::vector<ScrapeDimensionCandidate> measured;
    measured.reserve(picks.size());
    for (const Pick& pick : picks)
        measured.push_back({pick.source, pick.region, pick.width, pick.height});
    ScrapeDimensionWish wish;
    wish.preferredWidth = candidate.preferredWidth;
    wish.preferredHeight = candidate.preferredHeight;
    wish.tolerance = candidate.dimensionTolerance;
    wish.mode = candidate.dimensionMatch;
    wish.regionPriority = candidate.regionPriority;
    wish.sourcePreference = candidate.source;
    order = ScrapeDimensionRanker::Rank(measured, wish);
    return Step::Found;
}

ScrapeSlotProcessor::Step ScrapeSlotProcessor::DimensionSearch(const GameContext& context, const ScrapeCandidate& candidate, Found& found,
                                                               std::vector<std::string>& failures)
{
    std::vector<Pick> picks;
    std::vector<std::size_t> order;
    const Step ranked = RankedPicks(context, candidate, true, picks, order, failures);
    if (ranked != Step::Found)
        return ranked;
    int tried = 0;
    for (const std::size_t index : order)
    {
        if (tried++ >= m_services.options.maxCandidatesPerSource)
            break;
        const Step step = TryPick(context, candidate, picks[index], found, failures);
        if (step != Step::Missing)
            return step;
    }
    return Step::Missing;
}

ScrapeSlotProcessor::Step ScrapeSlotProcessor::ResolveGameMedia(const GameContext& context, const ScrapeCandidate& candidate, int level, Found& found,
                                                                std::vector<std::string>& failures)
{
    ScrapeRunState& state = *m_services.state;
    if (state.Cancelled())
        return Step::Cancelled;

    // Level 0 only: a verified file of this game and type in the cache satisfies the slot without any request.
    if (level == 0)
    {
        int removed = 0;
        std::vector<std::string> notes;
        // Only a file of a source the candidate allows: a cached ScreenScraper image does not fill a LaunchBox only slot (a record pinned for the type
        // is the user's choice and is always taken).
        const std::optional<MediaRecord> seed = m_services.cache->FindSeed(context.system->platform, context.game->cacheName,
                                                                           static_cast<std::int32_t>(candidate.gameType), context.system->systemId, removed, notes,
                                                                           candidate.source);
        state.CountStaleRemoved(removed);
        for (const std::string& note : notes)
            state.Note(note);
        if (seed)
        {
            found.outcome = ScrapeOutcome::Seeded;
            found.record = *seed;
            found.hasRecord = true;
            return Step::Found;
        }
    }

    if (candidate.HasDimensionSearch())
        return DimensionSearch(context, candidate, found, failures);

    for (const MediaSource source : ScrapeSourceOrder::For(candidate.source))
    {
        std::vector<Pick> picks;
        if (source == MediaSource::LaunchBox)
            GatherLaunchBox(context, candidate, true, picks, failures);
        else
            GatherScreenScraper(context, candidate, picks, failures);
        if (state.Cancelled())
            return Step::Cancelled;
        const Step step = TryPicks(context, candidate, picks, found, failures);
        if (step != Step::Missing)
            return step;
    }
    return Step::Missing;
}

ScrapeSlotProcessor::Step ScrapeSlotProcessor::ResolveStaticFile(const ScrapeCandidate& candidate, Found& found, std::vector<std::string>& failures) const
{
    std::error_code ec;
    if (candidate.staticFile.empty() || !std::filesystem::is_regular_file(candidate.staticFile, ec))
    {
        NoteFailure(failures, "the static file of a fallback does not exist");
        return Step::Missing;
    }
    MediaRecord record;
    record.SetSource(MediaSource::Local);
    record.storageLocation = CacheString(candidate.staticFile.generic_string());
    record.fileSize = std::filesystem::file_size(candidate.staticFile, ec);
    if (auto bytes = CacheFileIo::ReadAll(candidate.staticFile))
        if (const auto size = ImageSizeProbe::Probe(std::string_view(*bytes).substr(0, 262144)))
        {
            record.imageWidth = size->width;
            record.imageHeight = size->height;
        }
    found.outcome = ScrapeOutcome::StaticFile;
    found.record = record;
    found.hasRecord = true;
    return Step::Found;
}

ScrapeSlotProcessor::Step ScrapeSlotProcessor::ResolvePixelcade(const GameContext& context, const ScrapeCandidate& candidate, Found& found,
                                                                std::vector<std::string>& failures) const
{
    const PixelcadeIndex* index = m_services.pixelcade;
    if (index == nullptr || !index->Ready())
    {
        NoteFailure(failures, "Pixelcade: " + (index == nullptr ? std::string("the marquees folder is not available") : index->StateText()));
        return Step::Missing;
    }
    const ScrapeSystemWork& system = *context.system;
    const ScrapeGameWork& game = *context.game;
    if (system.pixelcadeId.empty())
    {
        NoteFailure(failures, PixelcadeNoId);
        return Step::Missing;
    }
    const PixelcadeMatch match = PixelcadeMatcher::Match(*index, system.pixelcadeId, game.romFileName, game.name);
    if (match.kind == PixelcadeMatch::Kind::None)
    {
        NoteFailure(failures, PixelcadeNoMarquee);
        return Step::Missing;
    }
    if (match.kind == PixelcadeMatch::Kind::Questionable)
    {
        PixelcadeReviewEntry entry;
        entry.systemId = system.systemId;
        entry.gameId = game.gameId;
        entry.gameName = game.name;
        entry.slotId = context.slot->slotId;
        entry.slotName = context.slot->slotName;
        entry.mediaType = candidate.gameType;
        entry.file = match.file;
        entry.fileName = match.fileName;
        entry.score = match.score;
        m_services.state->AddPixelcadeReview(entry);
        NoteFailure(failures, PixelcadeNoConfidentMatch);
        return Step::Missing;
    }
    MediaRecord record;
    record.SetSource(MediaSource::Pixelcade);
    record.SetMediaType(candidate.gameType);
    record.storageLocation = CacheString(std::filesystem::absolute(match.file).lexically_normal().generic_string());
    std::uint64_t size = 0;
    int width = 0;
    int height = 0;
    if (!ProbeFile(match.file, size, width, height))
    {
        NoteFailure(failures, "Pixelcade: the marquee file '" + match.fileName + "' cannot be read");
        return Step::Missing;
    }
    record.fileSize = size;
    record.imageWidth = width;
    record.imageHeight = height;
    found.outcome = ScrapeOutcome::Pixelcade;
    found.record = record;
    found.hasRecord = true;
    return Step::Found;
}

ScrapeSlotProcessor::Step ScrapeSlotProcessor::ResolveSystemImage(const ScrapeSystemWork& system, const ScrapeCandidate& candidate, Found& found,
                                                                  std::vector<std::string>& failures)
{
    ScrapeRunState& state = *m_services.state;
    if (system.existingSystemMedia.contains(candidate.systemType))
    {
        found.outcome = ScrapeOutcome::SystemMedia;
        found.hasRecord = false;
        return Step::Found;
    }
    if (state.Cancelled())
        return Step::Cancelled;

    const std::scoped_lock lock(m_systemImageMutex);
    const std::string key = system.systemId + "\n" + std::to_string(static_cast<int>(candidate.systemType));
    if (const auto done = m_systemImages.find(key); done != m_systemImages.end())
    {
        if (!done->second)
        {
            NoteFailure(failures, "the system has no such image");
            return Step::Missing;
        }
        found.outcome = ScrapeOutcome::SystemImage;
        found.record = *done->second;
        found.hasRecord = true;
        return Step::Found;
    }

    const std::int32_t systemType = static_cast<std::int32_t>(candidate.systemType);
    int removed = 0;
    std::vector<std::string> notes;
    const std::optional<MediaRecord> seed = m_services.cache->FindSystemSeed(system.platform, systemType, system.systemId, removed, notes);
    state.CountStaleRemoved(removed);
    for (const std::string& note : notes)
        state.Note(note);
    if (seed)
    {
        m_systemImages[key] = *seed;
        found.outcome = ScrapeOutcome::SystemImage;
        found.record = *seed;
        found.hasRecord = true;
        return Step::Found;
    }

    // Only ScreenScraper has images of systems (LaunchBox has no such list).
    if (candidate.source == ImageSource::LaunchBoxOnly)
    {
        NoteFailure(failures, "LaunchBox has no images of systems");
        return Step::Missing;
    }
    if (m_services.catalog == nullptr || m_services.screenScraper == nullptr || !state.ScreenScraperEnabled())
    {
        NoteFailure(failures, "ScreenScraper is not available for system images");
        return Step::Missing;
    }
    if (system.screenScraperId <= 0)
    {
        NoteFailure(failures, "ScreenScraper has no id for this system");
        return Step::Missing;
    }
    auto info = m_services.catalog->GetSystem(system.screenScraperId);
    if (!info)
    {
        if (info.error().error == ScreenScraperError::Cancelled)
            return Step::Cancelled;
        NoteFailure(failures, "ScreenScraper: " + info.error().text);
        return Step::Missing;
    }
    const std::string_view wantedType = ScreenScraperSystemMap::TypeStringForSystemMedia(candidate.systemType);
    std::vector<const ScreenScraperMediaEntry*> matches;
    for (const ScreenScraperMediaEntry& media : (*info)->medias)
        if (!wantedType.empty() && media.parent == "systeme" && media.type == wantedType)
            matches.push_back(&media);
    const std::vector<const ScreenScraperMediaEntry*> ordered = OrderByRegion(matches, candidate.regionPriority);
    if (ordered.empty())
    {
        m_systemImages[key] = std::nullopt;
        NoteFailure(failures, "ScreenScraper has no such image of the system");
        return Step::Missing;
    }

    int tried = 0;
    for (const ScreenScraperMediaEntry* media : ordered)
    {
        if (tried++ >= m_services.options.maxCandidatesPerSource)
            break;
        bool stop = false;
        const Step step = DownloadSystemImage(system, candidate.systemType, (*info)->systemId, *media, found, failures, stop);
        if (step == Step::Found)
        {
            m_systemImages[key] = found.record;
            found.outcome = ScrapeOutcome::SystemImage;
            return Step::Found;
        }
        if (step == Step::Cancelled)
            return Step::Cancelled;
        if (stop)
            break;
    }
    return Step::Missing;
}

ScrapeSlotProcessor::Step ScrapeSlotProcessor::DownloadSystemImage(const ScrapeSystemWork& system, SystemImageMediaType type,
                                                                   const std::string& screenScraperSystemId, const ScreenScraperMediaEntry& media,
                                                                   Found& found, std::vector<std::string>& failures, bool& stop)
{
    ScrapeRunState& state = *m_services.state;
    const std::int32_t systemType = static_cast<std::int32_t>(type);
    if (state.Cancelled())
        return Step::Cancelled;
    if (!media.crc.empty())
    {
        int hitRemoved = 0;
        std::vector<std::string> hitNotes;
        const auto hit = m_services.cache->FindHit({}, media.crc, system.platform, system.systemId, hitRemoved, hitNotes);
        state.CountStaleRemoved(hitRemoved);
        if (hit && hit->isSystemMedia && hit->systemMediaType == systemType)
        {
            found.record = *hit;
            found.hasRecord = true;
            return Step::Found;
        }
    }
    const std::string url = m_services.screenScraper->BuildSystemMediaUrl(screenScraperSystemId, media.type, media.region);
    auto image = m_services.downloader->Fetch(MediaSource::ScreenScraper, url, media.format, {});
    if (!image)
    {
        if (image.error().cancelled)
            return Step::Cancelled;
        if (!image.error().noMedia)
            NoteFailure(failures, "ScreenScraper: " + image.error().text);
        if (!state.ScreenScraperEnabled())
            stop = true;
        return Step::Missing;
    }
    const std::string location = m_services.cache->ReserveLocation(system.systemId, ScrapeCachePaths::SystemMediaFolderName,
                                                                   CacheEnumNames::SystemMediaType(systemType), image->extension);
    if (location.empty())
    {
        NoteFailure(failures, "the cache folder of the system cannot be written");
        stop = true;
        return Step::Missing;
    }
    if (auto written = m_services.cache->WriteReserved(system.systemId, location, image->bytes); !written)
    {
        m_services.cache->Release(system.systemId, location);
        NoteFailure(failures, "the image cannot be written to the cache: " + std::string(written.error().Message()));
        return Step::Missing;
    }
    state.CountFileWritten();
    MediaRecord record;
    record.platform = system.platform;
    record.isSystemMedia = true;
    record.SetSystemMediaType(type);
    record.SetSource(MediaSource::ScreenScraper);
    record.crc = Str(media.crc);
    record.md5 = Str(media.md5);
    record.sha1 = Str(media.sha1);
    record.region = Str(media.region);
    record.storageLocation = CacheString(location);
    record.fileSize = image->bytes.size();
    record.imageWidth = image->width;
    record.imageHeight = image->height;
    found.record = m_services.cache->AddRecord(record);
    state.CountNewRecord();
    found.hasRecord = true;
    found.created = true;
    return Step::Found;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// Slots

void ScrapeSlotProcessor::RunGameSlot(const ScrapeSystemWork& system, const ScrapeGameWork& game, const ScrapeSlot& slot)
{
    ScrapeRunState& state = *m_services.state;
    const GameContext context{&system, &game, &slot};
    ScrapeSlotResult result = NewResult(context);
    state.SlotStarted(system.systemId, game.name, slot.slotName);

    if (state.Cancelled())
    {
        result.outcome = ScrapeOutcome::Skipped;
        result.failure = "cancelled";
        state.AddResult(std::move(result));
        return;
    }

    // A slot whose image no longer fits the configuration: a record the user pinned for it is their choice, and stays. (Decided here, not by the
    // snapshot builder, because the cache is loaded and read under its lock only in the run.)
    if (!slot.mismatchReason.empty() && !slot.chain.empty())
    {
        const bool pinned = m_services.cache->IsPinned(system.platform, game.cacheName, static_cast<std::int32_t>(slot.chain.front().gameType)) ||
                            (slot.current.present && m_services.cache->IsPinned(system.platform, game.cacheName, slot.current.mediaType));
        if (pinned)
        {
            result.staleNodeId = GenericData::UniqueId();
            result.keptOldImage = true;
            Finish(std::move(result), ScrapeOutcome::Kept, "a record is pinned as the preferred image for this slot");
            return;
        }
    }

    std::vector<std::string> failures;
    for (std::size_t level = 0; level < slot.chain.size(); ++level)
    {
        const ScrapeCandidate& candidate = slot.chain[level];
        Found found;
        Step step = Step::Missing;
        switch (candidate.kind)
        {
        case ScrapeCandidate::Kind::GameMedia:
            if (candidate.source == ImageSource::PixelcadeOnly)
                step = ResolvePixelcade(context, candidate, found, failures);
            else
                step = ResolveGameMedia(context, candidate, static_cast<int>(level), found, failures);
            break;
        case ScrapeCandidate::Kind::StaticFile:
            step = ResolveStaticFile(candidate, found, failures);
            break;
        case ScrapeCandidate::Kind::SystemMedia:
            if (candidate.source == ImageSource::PixelcadeOnly)
            {
                NoteFailure(failures, PixelcadeNoSystemImages);
                break;
            }
            step = ResolveSystemImage(system, candidate, found, failures);
            if (step == Step::Found && found.outcome == ScrapeOutcome::SystemImage)
            {
                // The system's own image is new in the project: report it once. The game's slot gets no node of its own.
                bool first = false;
                {
                    const std::scoped_lock lock(m_systemImageMutex);
                    first = m_systemImagesReported.insert(system.systemId + "\n" + std::to_string(static_cast<int>(candidate.systemType))).second;
                }
                if (first)
                {
                    ScrapeSlotResult image;
                    image.outcome = ScrapeOutcome::SystemImage;
                    image.systemId = system.systemId;
                    image.isSystemSlot = true;
                    image.level = 0;
                    image.hasRecord = true;
                    image.record = found.record;
                    state.AddResult(std::move(image));
                }
                found.outcome = ScrapeOutcome::SystemMedia;
                found.hasRecord = false;
            }
            break;
        }
        if (step == Step::Missing && state.Cancelled())
            step = Step::Cancelled;
        if (step == Step::Cancelled)
        {
            result.outcome = ScrapeOutcome::Skipped;
            result.failure = "cancelled";
            state.AddResult(std::move(result));
            return;
        }
        if (step == Step::Found)
        {
            // A local file has no type of its own: it is the type the slot asks for.
            if (found.outcome == ScrapeOutcome::StaticFile && slot.chain.front().kind == ScrapeCandidate::Kind::GameMedia)
                found.record.SetMediaType(slot.chain.front().gameType);
            result.outcome = found.outcome;
            result.level = static_cast<int>(level);
            result.hasRecord = found.hasRecord;
            result.record = found.record;
            state.AddResult(std::move(result));
            return;
        }
    }

    if (!slot.mismatchReason.empty())
    {
        FinishMismatched(std::move(result), slot, failures);
        return;
    }
    // Only a source that could not be asked is a failure; "no marquee for this game" is an answer (NotFound).
    std::vector<std::string> notAsked;
    for (const std::string& failure : failures)
        if (!IsDefinitiveFailure(failure))
            notAsked.push_back(failure);
    if (!notAsked.empty())
    {
        result.outcome = ScrapeOutcome::Failed;
        result.failure = Joined(failures);
    }
    else
        result.outcome = ScrapeOutcome::NotFound;
    state.AddResult(std::move(result));
}

// A slot whose image no longer fits the configuration and for which nothing was found. Only a definitive answer clears it: every source the
// configuration allows was asked and has no image of the chain's types for the game (or does not know the game or system). A source that could not be
// asked (an error, ScreenScraper off for the run, no LaunchBox data, a failed download) is no answer: the old image stays.
void ScrapeSlotProcessor::FinishMismatched(ScrapeSlotResult result, const ScrapeSlot& slot, const std::vector<std::string>& failures)
{
    std::vector<std::string> notAsked;
    for (const std::string& failure : failures)
        if (!IsDefinitiveFailure(failure))
            notAsked.push_back(failure);

    if (!notAsked.empty())
    {
        std::vector<std::string> names;
        for (const std::string& failure : notAsked)
        {
            const std::string name = failure.starts_with("LaunchBox")       ? "LaunchBox"
                                     : failure.starts_with("ScreenScraper") ? "ScreenScraper"
                                     : failure.starts_with("Pixelcade")     ? "Pixelcade"
                                                                            : std::string();
            if (!name.empty() && std::find(names.begin(), names.end(), name) == names.end())
                names.push_back(name);
        }
        std::string who;
        for (const std::string& name : names)
            who += (who.empty() ? "" : " and ") + name;
        result.staleNodeId = GenericData::UniqueId();
        result.keptOldImage = true;
        Finish(std::move(result), ScrapeOutcome::Kept,
               (who.empty() ? std::string("a source") : who) + " could not be asked, the old image stays (" + Joined(notAsked) + ")");
        return;
    }
    // Definitive: the node goes (the result still names it); the cache keeps its record and file.
    std::vector<MediaSource> asked;
    for (const ScrapeCandidate& candidate : slot.chain)
        if (candidate.kind == ScrapeCandidate::Kind::GameMedia)
        {
            std::vector<MediaSource> sources = ScrapeSourceOrder::For(candidate.source);
            if (candidate.source == ImageSource::PixelcadeOnly)
                sources.push_back(MediaSource::Pixelcade);
            for (const MediaSource source : sources)
                if (std::find(asked.begin(), asked.end(), source) == asked.end())
                    asked.push_back(source);
        }
    std::string who;
    for (const MediaSource source : asked)
        who += (who.empty() ? "" : " and ") + SourceLabel(source);
    Finish(std::move(result), ScrapeOutcome::Cleared,
           slot.mismatchReason + (who.empty() ? std::string(" and nothing else can supply an image") : " and " + who + (asked.size() == 1 ? " has" : " have") + " no image"));
}

void ScrapeSlotProcessor::RunSystemSlot(const ScrapeSystemWork& system, const ScrapeSlot& slot)
{
    ScrapeRunState& state = *m_services.state;
    const GameContext context{&system, nullptr, &slot};
    ScrapeSlotResult result = NewResult(context);
    state.SlotStarted(system.systemId, std::string(), slot.slotName);
    if (state.Cancelled())
    {
        result.outcome = ScrapeOutcome::Skipped;
        result.failure = "cancelled";
        state.AddResult(std::move(result));
        return;
    }
    std::vector<std::string> failures;
    for (std::size_t level = 0; level < slot.chain.size(); ++level)
    {
        const ScrapeCandidate& candidate = slot.chain[level];
        Found found;
        Step step = Step::Missing;
        if (candidate.kind == ScrapeCandidate::Kind::SystemMedia)
        {
            // Pixelcade has no images of systems: an answer, not a failure.
            if (candidate.source != ImageSource::PixelcadeOnly)
                step = ResolveSystemImage(system, candidate, found, failures);
        }
        else if (candidate.kind == ScrapeCandidate::Kind::StaticFile)
            step = ResolveStaticFile(candidate, found, failures);
        if (step == Step::Missing && state.Cancelled())
            step = Step::Cancelled;
        if (step == Step::Cancelled)
        {
            result.outcome = ScrapeOutcome::Skipped;
            result.failure = "cancelled";
            state.AddResult(std::move(result));
            return;
        }
        if (step == Step::Found)
        {
            if (found.outcome == ScrapeOutcome::SystemImage)
            {
                const std::scoped_lock lock(m_systemImageMutex);
                m_systemImagesReported.insert(system.systemId + "\n" + std::to_string(static_cast<int>(candidate.systemType)));
            }
            if (found.outcome == ScrapeOutcome::StaticFile && slot.chain.front().kind == ScrapeCandidate::Kind::SystemMedia)
            {
                found.record.isSystemMedia = true;
                found.record.SetSystemMediaType(slot.chain.front().systemType);
            }
            result.outcome = found.outcome == ScrapeOutcome::SystemMedia ? ScrapeOutcome::SystemImage : found.outcome;
            result.level = static_cast<int>(level);
            result.hasRecord = found.hasRecord;
            result.record = found.record;
            state.AddResult(std::move(result));
            return;
        }
    }
    if (!failures.empty())
    {
        result.outcome = ScrapeOutcome::Failed;
        result.failure = Joined(failures);
    }
    else
        result.outcome = ScrapeOutcome::NotFound;
    state.AddResult(std::move(result));
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// Re-evaluate and alternatives

bool ScrapeSlotProcessor::SamePicture(std::string_view urlA, std::string_view crcA, std::string_view urlB, std::string_view crcB)
{
    return (!urlA.empty() && urlA == urlB) || (!crcA.empty() && crcA == crcB);
}

void ScrapeSlotProcessor::Finish(ScrapeSlotResult result, ScrapeOutcome outcome, const std::string& failure)
{
    result.outcome = outcome;
    result.failure = failure;
    m_services.state->AddResult(std::move(result));
}

void ScrapeSlotProcessor::RunReevaluateSlot(const ScrapeSystemWork& system, const ScrapeGameWork& game, const ScrapeSlot& slot)
{
    ScrapeRunState& state = *m_services.state;
    const GameContext context{&system, &game, &slot};
    ScrapeSlotResult result = NewResult(context);
    state.SlotStarted(system.systemId, game.name, slot.slotName);
    // Only a replacement carries the node: every other end leaves the node alone.
    const GenericData::UniqueId nodeToReplace = result.staleNodeId;
    result.staleNodeId = GenericData::UniqueId();
    if (state.Cancelled())
    {
        Finish(std::move(result), ScrapeOutcome::Skipped, "cancelled");
        return;
    }
    if (slot.chain.empty() || slot.chain.front().kind != ScrapeCandidate::Kind::GameMedia || !slot.current.present)
    {
        Finish(std::move(result), ScrapeOutcome::Unchanged);
        return;
    }
    const ScrapeCandidate& candidate = slot.chain.front();
    const bool pixelcade = candidate.source == ImageSource::PixelcadeOnly;
    // A Pixelcade slot has nothing to rank: its marquee is the one the matcher finds. Only a slot filled by a fallback tries it again.
    if (pixelcade && !slot.fallbackFilled)
    {
        Finish(std::move(result), ScrapeOutcome::Unchanged);
        return;
    }

    std::vector<std::string> failures;
    Found found;
    Step step = Step::Missing;
    if (pixelcade)
        step = ResolvePixelcade(context, candidate, found, failures);
    else if (slot.fallbackFilled)
        step = ResolveGameMedia(context, candidate, 0, found, failures);
    else
    {
        if (m_services.cache->IsPinned(system.platform, game.cacheName, static_cast<std::int32_t>(candidate.gameType)))
        {
            Finish(std::move(result), ScrapeOutcome::Unchanged, "a record is pinned for this slot");
            return;
        }
        std::vector<Pick> picks;
        std::vector<std::size_t> order;
        step = RankedPicks(context, candidate, false, picks, order, failures);
        if (step == Step::Found)
        {
            step = Step::Missing;
            int tried = 0;
            for (const std::size_t index : order)
            {
                if (tried++ >= m_services.options.maxCandidatesPerSource)
                    break;
                // The best candidate is what the node holds already: nothing to do.
                if (SamePicture(picks[index].url, picks[index].crc, slot.current.sourceUrl, slot.current.crc))
                {
                    Finish(std::move(result), ScrapeOutcome::Unchanged);
                    return;
                }
                step = TryPick(context, candidate, picks[index], found, failures);
                if (step != Step::Missing)
                    break;
            }
        }
    }
    if (step == Step::Missing && state.Cancelled())
        step = Step::Cancelled;
    if (step == Step::Cancelled)
    {
        Finish(std::move(result), ScrapeOutcome::Skipped, "cancelled");
        return;
    }
    if (step == Step::Found && found.hasRecord &&
        !(found.record.mediaType == slot.current.mediaType &&
          SamePicture(found.record.sourceUrl.text, found.record.crc.text, slot.current.sourceUrl, slot.current.crc)))
    {
        result.outcome = found.outcome;
        result.level = 0;
        result.hasRecord = true;
        result.record = found.record;
        result.staleNodeId = nodeToReplace;
        state.AddResult(std::move(result));
        return;
    }
    const bool notAsked = std::any_of(failures.begin(), failures.end(), [](const std::string& failure) { return !IsDefinitiveFailure(failure); });
    if (step == Step::Found)
        Finish(std::move(result), ScrapeOutcome::Unchanged);
    else if (notAsked)
        Finish(std::move(result), ScrapeOutcome::Failed, Joined(failures));
    else
        Finish(std::move(result), ScrapeOutcome::Unchanged);
}

void ScrapeSlotProcessor::FetchGameAlternatives(const ScrapeSystemWork& system, const ScrapeGameWork& game, const ScrapeSlot& slot)
{
    ScrapeRunState& state = *m_services.state;
    const GameContext context{&system, &game, &slot};
    ScrapeSlotResult result = NewResult(context);
    result.staleNodeId = GenericData::UniqueId();
    state.SlotStarted(system.systemId, game.name, slot.slotName);
    std::vector<std::string> failures;
    std::set<GameImageMediaType> done;
    const std::size_t addedBefore = state.Counts().alternativesAdded;
    for (const ScrapeCandidate& candidate : slot.chain)
    {
        if (candidate.kind != ScrapeCandidate::Kind::GameMedia || !done.insert(candidate.gameType).second)
            continue;
        for (const MediaSource source : ScrapeSourceOrder::ForDimensionSearch(candidate.source))
        {
            std::vector<Pick> picks;
            if (source == MediaSource::LaunchBox)
                GatherLaunchBox(context, candidate, false, picks, failures);
            else
                GatherScreenScraper(context, candidate, picks, failures);
            int looked = 0;
            for (const Pick& pick : picks)
            {
                if (state.Cancelled())
                    break;
                if (looked++ >= m_services.options.maxAlternativesPerTypeAndSource)
                    break;
                Found found;
                const Step step = TryPick(context, candidate, pick, found, failures);
                if (step == Step::Cancelled)
                    break;
                if (step == Step::Found && found.created)
                    state.AddAlternative(found.record);
                if (pick.source == MediaSource::ScreenScraper && !state.ScreenScraperEnabled())
                    break;
            }
        }
    }
    if (state.Cancelled())
        Finish(std::move(result), ScrapeOutcome::Skipped, "cancelled");
    else if (state.Counts().alternativesAdded == addedBefore && !failures.empty())
        Finish(std::move(result), ScrapeOutcome::Failed, Joined(failures));
    else
        Finish(std::move(result), ScrapeOutcome::Unchanged);
}

void ScrapeSlotProcessor::FetchSystemAlternatives(const ScrapeSystemWork& system, const ScrapeSlot& slot)
{
    ScrapeRunState& state = *m_services.state;
    const GameContext context{&system, nullptr, &slot};
    ScrapeSlotResult result = NewResult(context);
    result.staleNodeId = GenericData::UniqueId();
    state.SlotStarted(system.systemId, std::string(), slot.slotName);
    std::vector<std::string> failures;
    std::set<SystemImageMediaType> done;
    const std::size_t addedBefore = state.Counts().alternativesAdded;
    for (const ScrapeCandidate& candidate : slot.chain)
    {
        if (candidate.kind != ScrapeCandidate::Kind::SystemMedia || !done.insert(candidate.systemType).second)
            continue;
        // Only ScreenScraper has images of systems.
        if (candidate.source == ImageSource::PixelcadeOnly || candidate.source == ImageSource::LaunchBoxOnly)
            continue;
        if (m_services.catalog == nullptr || m_services.screenScraper == nullptr || !state.ScreenScraperEnabled())
        {
            NoteFailure(failures, "ScreenScraper is not available for system images");
            continue;
        }
        if (system.screenScraperId <= 0)
        {
            NoteFailure(failures, "ScreenScraper has no id for this system");
            continue;
        }
        auto info = m_services.catalog->GetSystem(system.screenScraperId);
        if (!info)
        {
            if (info.error().error != ScreenScraperError::Cancelled)
                NoteFailure(failures, "ScreenScraper: " + info.error().text);
            continue;
        }
        const std::string_view wantedType = ScreenScraperSystemMap::TypeStringForSystemMedia(candidate.systemType);
        std::vector<const ScreenScraperMediaEntry*> matches;
        for (const ScreenScraperMediaEntry& media : (*info)->medias)
            if (!wantedType.empty() && media.parent == "systeme" && media.type == wantedType)
                matches.push_back(&media);
        int looked = 0;
        for (const ScreenScraperMediaEntry* media : OrderByRegion(matches, candidate.regionPriority))
        {
            if (state.Cancelled() || looked++ >= m_services.options.maxAlternativesPerTypeAndSource)
                break;
            Found found;
            bool stop = false;
            const Step step = DownloadSystemImage(system, candidate.systemType, (*info)->systemId, *media, found, failures, stop);
            if (step == Step::Cancelled)
                break;
            if (step == Step::Found && found.created)
                state.AddAlternative(found.record);
            if (stop)
                break;
        }
    }
    if (state.Cancelled())
        Finish(std::move(result), ScrapeOutcome::Skipped, "cancelled");
    else if (state.Counts().alternativesAdded == addedBefore && !failures.empty())
        Finish(std::move(result), ScrapeOutcome::Failed, Joined(failures));
    else
        Finish(std::move(result), ScrapeOutcome::Unchanged);
}

} // namespace RetroManager
