// An optional trial of the export on a real collection. It runs only when RETRO_REAL_PROJECT (a project folder) and RETRO_REAL_EXPORT_ROOT (an
// empty or RetroManager-written folder to export into) are both set. The project is loaded and imported in memory (never saved); the sources it names
// are only read. Written files: only below RETRO_REAL_EXPORT_ROOT. Without the variables the test returns at once and prints nothing.
//
//   RETRO_REAL_EXPORT_SYSTEMS  comma separated system ids to export (default: the first two console or handheld systems of the project that have
//                              included games); every other system is excluded in memory
//   RETRO_REAL_EXPORT_MAX_GB   when the plan has to write more than this (default 20), the plan summary is printed and nothing is written
//
// With the destination's ExportMedia on (the test sets it), the scraped pictures of the slots with an output tag and the composed mix pictures are part of
// the export. Counts printed for them: the published files by origin kind (cache file, file used in place, composed), the estimate against the real size
// of the composed pictures, the seconds of the snapshot (taken on its own once), the plan and the export, whether a sample of the composed PNGs decodes at
// the canvas size and whether every published file is at the destination.
//
// Counts, sizes and times are printed; file and game names never are.

// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

#include "Browser/BrowserFormat.h"
#include "Data/Destinations/Destination.h"
#include "Data/Destinations/Destinations.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "Export/ExportManifest.h"
#include "Path.h"
#include "Export/ExportPlanReport.h"
#include "Export/ExportService.h"
#include "Export/ExportSnapshotBuilder.h"
#include "GDCommandStack.h"
#include "GDDescription.h"
#include "GDDocument.h"
#include "GDLoader.h"
#include "GDImage.h"
#include "GDRegistry.h"
#include "GameLists/GameListReader.h"
#include "Import/ImportRequest.h"
#include "Import/ImportService.h"
#include "Systems/RetroSystemTable.h"

using namespace GenericData;
using namespace RetroManager;

namespace fs = std::filesystem;

namespace
{

std::string Env(const char* name)
{
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, name) != 0 || value == nullptr)
        return {};
    std::string text(value);
    std::free(value);
    return text;
}

double PeakMegabytes()
{
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb = sizeof(counters);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
        return 0.0;
    return static_cast<double>(counters.PeakWorkingSetSize) / (1024.0 * 1024.0);
}

double Since(std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

std::string Mb(std::uint64_t bytes)
{
    return BrowserFormat::Size(bytes);
}

struct Listing
{
    std::size_t files = 0;
    std::uint64_t bytes = 0;
};

// Counts files (listing only, no reads of content).
Listing List(const fs::path& folder)
{
    Listing listing;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
    {
        std::error_code fileEc;
        if (it->is_regular_file(fileEc))
        {
            ++listing.files;
            listing.bytes += it->file_size(fileEc);
        }
    }
    return listing;
}

std::vector<RetroSystem*> SystemsOf(GDDocument& document)
{
    std::vector<RetroSystem*> result;
    for (const auto& child : document.Root()->Children())
    {
        if (dynamic_cast<GamesData*>(child.get()) == nullptr)
            continue;
        for (const auto& item : child->Children())
        {
            if (dynamic_cast<RetroSystems*>(item.get()) == nullptr)
                continue;
            for (const auto& system : item->Children())
            {
                if (auto* typed = dynamic_cast<RetroSystem*>(system.get()))
                    result.push_back(typed);
            }
        }
    }
    return result;
}

std::size_t IncludedGames(const RetroSystem& system)
{
    std::size_t count = 0;
    for (const auto& child : system.Children())
    {
        const auto* game = dynamic_cast<const RetroGame*>(child.get());
        if (game != nullptr && game->IsIncluded())
            ++count;
    }
    return count;
}

std::vector<std::string> Split(const std::string& text)
{
    std::vector<std::string> parts;
    std::stringstream stream(text);
    std::string part;
    while (std::getline(stream, part, ','))
    {
        if (!part.empty())
            parts.push_back(part);
    }
    return parts;
}

struct KindTotals
{
    std::size_t files = 0;
    std::uint64_t bytes = 0;
};

// What a plan will do, by file role and by kind of source; problems by kind. Counts only.
void PrintPlan(const char* label, const ExportRunPlan& plan)
{
    std::map<std::string, KindTotals> byRole;
    KindTotals fromImage;
    KindTotals fromFolder;
    for (const ExportRunPlanItem& item : plan.items)
    {
        if (item.action != ExportAction::Add && item.action != ExportAction::Replace)
            continue;
        KindTotals& role = byRole[std::string(ExportFileRoles::Name(item.role))];
        ++role.files;
        role.bytes += item.size;
        if (item.sourceIndex < plan.sources.size())
        {
            KindTotals& from = plan.sources[item.sourceIndex].isImage ? fromImage : fromFolder;
            ++from.files;
            from.bytes += item.size;
        }
    }
    std::printf("RETRO_REAL_EXPORT %s: %s; plan %.2f s (gathering the wanted files included)\n", label, plan.SummaryText().c_str(), plan.seconds);
    for (const auto& [role, totals] : byRole)
        std::printf("  to copy, %-9s %8zu files %12s\n", role.c_str(), totals.files, Mb(totals.bytes).c_str());
    std::printf("  to copy from image sources: %zu files %s; from folder sources: %zu files %s\n", fromImage.files, Mb(fromImage.bytes).c_str(), fromFolder.files,
                Mb(fromFolder.bytes).c_str());
    std::size_t published = 0;
    std::size_t composed = 0;
    std::size_t sources = 0;
    for (const ExportRunPlanItem& item : plan.items)
    {
        if ((item.action != ExportAction::Add && item.action != ExportAction::Replace) || item.role != ExportFileRole::Media)
            continue;
        if (item.origin.kind == ExportOriginKind::Composed)
            ++composed;
        else if (item.origin.kind == ExportOriginKind::Source)
            ++sources;
        else
            ++published;
    }
    std::printf("  media to copy by origin: %zu published from the scrape (cache files and files in place), %zu composed mix pictures, %zu from sources; composedToCopy %zu, "
                "estimated bytes %s of %s to copy\n",
                published, composed, sources, plan.composedToCopy, Mb(plan.bytesEstimated).c_str(), Mb(plan.bytesToCopy).c_str());
    std::size_t listBytes = 0;
    for (const ExportGameListWork& work : plan.gameLists)
        listBytes += work.text.size();
    std::printf("  game lists: %zu to write, %zu bytes of text\n", plan.GameListsToWrite(), listBytes);
    std::map<std::string, std::size_t> problems;
    for (const ExportProblem& problem : plan.problems)
        ++problems[ExportPlanReport::KindName(problem.kind)];
    for (const auto& [kind, count] : problems)
        std::printf("  problems, %-24s %zu\n", kind.c_str(), count);
    for (const ExportProblem& problem : plan.problems)
    {
        // The two notes whose text names no game or file.
        if (problem.kind == ExportProblemKind::Note && problem.path.empty() && (problem.message.starts_with("MameListXmlPath") || problem.message.starts_with("no BIOS list") ||
                                                                              problem.message.find("MD5 values") != std::string::npos || problem.message.starts_with("no source is marked")))
            std::printf("  note: %s\n", problem.message.size() > 200 ? problem.message.substr(0, 200).c_str() : problem.message.c_str());
    }
    std::fflush(stdout);
}

void PrintResult(const char* label, const ExportRunResult& result)
{
    const double mbPerSecond = result.seconds > 0.0 ? static_cast<double>(result.bytesCopied) / (1024.0 * 1024.0) / result.seconds : 0.0;
    std::printf("RETRO_REAL_EXPORT %s: %s; %zu failure(s); %.1f s, %.1f MB/s; error: '%s'\n", label, result.SummaryText().c_str(), result.failures.size(), result.seconds,
                mbPerSecond, result.error.c_str());
    std::printf("  game list entries added %zu, updated %zu, removed %zu\n", result.entriesAdded, result.entriesUpdated, result.entriesRemoved);
    std::fflush(stdout);
}

// Every file under the root is in the manifest (or is .retromanager), and every manifest file is there with its size.
void CheckFolderAgainstManifest(const fs::path& root)
{
    const std::expected<ExportManifest, Error> manifest = ExportManifest::Load(root);
    REQUIRE_MESSAGE(manifest.has_value(), (manifest ? "" : manifest.error().ToString()));
    std::size_t missing = 0;
    std::size_t wrongSize = 0;
    for (const auto& [path, file] : manifest->Files())
    {
        std::error_code ec;
        const fs::path onDisk = root / Path::FromUtf8(path);
        if (!fs::is_regular_file(onDisk, ec))
            ++missing;
        else if (fs::file_size(onDisk, ec) != file.size)
            ++wrongSize;
    }
    std::size_t stray = 0;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
    {
        if (!it->is_regular_file())
            continue;
        const std::string relative = Path::ToUtf8(fs::relative(it->path(), root));
        if (relative.starts_with(".retromanager/"))
            continue;
        if (manifest->Find(relative) == nullptr)
            ++stray;
    }
    std::printf("RETRO_REAL_EXPORT folder check: %zu manifest file(s), %zu missing, %zu of the wrong size, %zu file(s) not in the manifest\n", manifest->Count(), missing, wrongSize,
                stray);
    CHECK(missing == 0);
    CHECK(wrongSize == 0);
    CHECK(stray == 0);
}

// What the snapshot says the games publish, by kind and (for the composed pictures) by canvas size. Counts only.
struct PublishedCounts
{
    std::size_t cacheFiles = 0;
    std::size_t placeFiles = 0;
    std::size_t composed = 0;
    std::map<std::pair<int, int>, std::size_t> canvases;
};

PublishedCounts CountPublished(const ExportSnapshot& snapshot)
{
    PublishedCounts counts;
    for (const ExportSystemSnapshot& system : snapshot.systems)
    {
        for (const ExportGameSnapshot& game : system.games)
        {
            for (const ExportPublishedMedia& media : game.published)
            {
                if (media.kind == ExportOriginKind::CacheFile)
                    ++counts.cacheFiles;
                else if (media.kind == ExportOriginKind::PlaceFile)
                    ++counts.placeFiles;
                else if (media.kind == ExportOriginKind::Composed)
                {
                    ++counts.composed;
                    const MixLevelPlan* level = media.plan != nullptr ? media.plan->Active() : nullptr;
                    if (level != nullptr)
                        ++counts.canvases[{level->canvasWidth, level->canvasHeight}];
                }
            }
        }
    }
    return counts;
}

// After a whole export: every file the snapshot publishes is at the destination (and in the manifest), and a sample of the composed PNGs decodes at the
// canvas size of its plan. Counts only.
void CheckPublished(const fs::path& root, const ExportSnapshot& snapshot, std::size_t sampleOf)
{
    const std::expected<ExportManifest, Error> manifest = ExportManifest::Load(root);
    REQUIRE_MESSAGE(manifest.has_value(), (manifest ? "" : manifest.error().ToString()));
    std::size_t expected = 0;
    std::size_t missing = 0;
    std::size_t notInManifest = 0;
    std::size_t composed = 0;
    std::size_t sampled = 0;
    std::size_t decodeFailed = 0;
    std::size_t wrongSize = 0;
    std::uint64_t composedBytes = 0;
    for (const ExportSystemSnapshot& system : snapshot.systems)
    {
        for (const ExportGameSnapshot& game : system.games)
        {
            for (const ExportPublishedMedia& media : game.published)
            {
                ++expected;
                const bool isComposed = media.kind == ExportOriginKind::Composed;
                const std::string relative = "roms/" + system.folderName + "/media/" + media.tag + "/" + game.mediaName +
                                             (isComposed ? std::string(".png") : Path::ToNativeUtf8(Path::FromUtf8(media.file).extension()));
                const ExportManifestFile* record = manifest->Find(relative);
                std::error_code ec;
                if (!fs::is_regular_file(root / Path::FromUtf8(relative), ec))
                    ++missing;
                if (record == nullptr)
                    ++notInManifest;
                if (!isComposed)
                    continue;
                ++composed;
                if (record != nullptr)
                    composedBytes += record->size;
                if (sampleOf == 0 || (composed % sampleOf) != 0)
                    continue;
                ++sampled;
                const MixLevelPlan* level = media.plan != nullptr ? media.plan->Active() : nullptr;
                const std::expected<std::shared_ptr<GDImage>, Error> image = GDImage::DecodeFile(root / Path::FromUtf8(relative));
                if (!image)
                    ++decodeFailed;
                else if (level == nullptr || (*image)->width != level->canvasWidth || (*image)->height != level->canvasHeight)
                    ++wrongSize;
            }
        }
    }
    std::printf("RETRO_REAL_EXPORT published check: %zu published file(s) expected, %zu missing at the destination, %zu not in the manifest; %zu composed (real size %s), "
                "%zu sampled: %zu did not decode, %zu not at the canvas size\n",
                expected, missing, notInManifest, composed, Mb(composedBytes).c_str(), sampled, decodeFailed, wrongSize);
    std::fflush(stdout);
    CHECK(missing == 0);
    CHECK(notInManifest == 0);
    CHECK(decodeFailed == 0);
    CHECK(wrongSize == 0);
}

bool Resolves(const fs::path& folder, const std::string& value)
{
    return value.empty() || fs::exists(folder / Path::FromUtf8(value.starts_with("./") ? value.substr(2) : value));
}

ExportRequest RequestFor(const Destination& destination, ExportMode mode)
{
    ExportRequest request;
    request.destination = destination.Id();
    request.mode = mode;
    return request;
}

// One game list: well-formed, one entry per exported game, every path and media tag resolves.
void CheckGameList(const fs::path& root, const std::string& system, std::size_t exportedGames)
{
    const fs::path folder = root / "roms" / system;
    const std::expected<GameListResult, Error> list = GameListReader::LoadFile(folder / "gamelist.xml");
    REQUIRE_MESSAGE(list.has_value(), (list ? "" : list.error().ToString()));
    std::size_t entries = list->list.games.size();
    std::size_t pathsMissing = 0;
    std::size_t mediaTags = 0;
    std::size_t mediaMissing = 0;
    for (const GameListEntry& entry : list->list.games)
    {
        if (!Resolves(folder, entry.romPath))
            ++pathsMissing;
        const std::string* tags[] = {&entry.image,    &entry.thumbnail, &entry.marquee,   &entry.fanart,   &entry.boxback, &entry.bezel, &entry.map,     &entry.mix,
                                     &entry.titleshot, &entry.wheel,     &entry.magazine,  &entry.cartridge, &entry.boxart,  &entry.video, &entry.manual};
        for (const std::string* tag : tags)
        {
            if (tag->empty())
                continue;
            ++mediaTags;
            if (!Resolves(folder, *tag))
                ++mediaMissing;
        }
    }
    std::printf("RETRO_REAL_EXPORT game list of %s: %zu entries for %zu exported games; %zu ROM paths and %zu of %zu media paths do not resolve\n", system.c_str(), entries,
                exportedGames, pathsMissing, mediaMissing, mediaTags);
    CHECK(entries == exportedGames);
    CHECK(pathsMissing == 0);
    CHECK(mediaMissing == 0);
}

} // namespace

TEST_CASE("A real project can be exported to a trial folder (only with RETRO_REAL_PROJECT and RETRO_REAL_EXPORT_ROOT)")
{
    const std::string projectFolder = Env("RETRO_REAL_PROJECT");
    const std::string exportRoot = Env("RETRO_REAL_EXPORT_ROOT");
    if (projectFolder.empty() || exportRoot.empty())
        return;
    const fs::path root = Path::FromUtf8(exportRoot);
    REQUIRE(fs::is_directory(root));
    std::uint64_t capBytes = 20ull * 1024 * 1024 * 1024;
    if (const std::string cap = Env("RETRO_REAL_EXPORT_MAX_GB"); !cap.empty())
        capBytes = static_cast<std::uint64_t>(std::atof(cap.c_str()) * 1024.0 * 1024.0 * 1024.0);

    const fs::path assets = RETRO_ASSETS_DIR;
    std::expected<RetroSystemTable, Error> table = RetroSystemTable::Load(assets / "Data" / "Systems.json");
    REQUIRE_MESSAGE(table.has_value(), (table ? "" : table.error().ToString()));
    GDDocument document("RealProject");
    GDLoader loader(GDDescription::Instance());
    const std::expected<void, Error> loaded = loader.LoadProject(document, Path::FromUtf8(projectFolder));
    REQUIRE_MESSAGE(loaded.has_value(), (loaded ? "" : loaded.error().ToString()));
    GDCommandStack stack;
    ImportRequest importRequest;
    importRequest.kind = ImportCommandKind::ImportData;
    const std::expected<ImportResult, Error> imported = ImportService::Run(document, stack, importRequest, *table);
    REQUIRE_MESSAGE(imported.has_value(), (imported ? "" : imported.error().ToString()));

    // The scope: the named systems, else the first two console or handheld systems that have included games. Others are excluded in memory.
    std::vector<std::string> wantedIds = Split(Env("RETRO_REAL_EXPORT_SYSTEMS"));
    std::vector<RetroSystem*> systems = SystemsOf(document);
    if (wantedIds.empty())
    {
        for (RetroSystem* system : systems)
        {
            const RetroSystemInfo* info = table->Find(system->Name());
            if (info != nullptr && !info->isArcade && (info->category == RetroSystemCategory::Console || info->category == RetroSystemCategory::Handheld) && IncludedGames(*system) > 0 &&
                wantedIds.size() < 2)
                wantedIds.push_back(system->Name());
        }
    }
    std::vector<RetroSystem*> chosen;
    std::size_t gamesInScope = 0;
    for (RetroSystem* system : systems)
    {
        const bool inScope = std::find(wantedIds.begin(), wantedIds.end(), system->Name()) != wantedIds.end();
        system->SetIsIncluded(inScope);
        if (inScope)
        {
            chosen.push_back(system);
            gamesInScope += IncludedGames(*system);
        }
    }
    std::string ids;
    for (const RetroSystem* system : chosen)
        ids += (ids.empty() ? "" : ",") + system->Name();
    std::printf("RETRO_REAL_EXPORT systems chosen: %s; %zu included games; cap %s\n", ids.c_str(), gamesInScope, Mb(capBytes).c_str());
    std::size_t withImage = 0;
    std::size_t withVideo = 0;
    std::size_t withManual = 0;
    for (const RetroSystem* system : chosen)
    {
        for (const auto& child : system->Children())
        {
            const auto* game = dynamic_cast<const RetroGame*>(child.get());
            if (game == nullptr || !game->IsIncluded())
                continue;
            withImage += game->ImagePath().empty() ? 0 : 1;
            withVideo += game->VideoPath().empty() ? 0 : 1;
            withManual += game->ManualPath().empty() ? 0 : 1;
        }
    }
    std::printf("RETRO_REAL_EXPORT included games with an image path: %zu, a video path: %zu, a manual path: %zu\n", withImage, withVideo, withManual);
    if (chosen.empty())
        return;

    // The destination, in memory only.
    Destinations* destinations = nullptr;
    for (const auto& child : document.Root()->Children())
    {
        if (auto* typed = dynamic_cast<Destinations*>(child.get()))
            destinations = typed;
    }
    REQUIRE(destinations != nullptr);
    auto created = GDRegistry::Instance().Create<Destination>(CreateMode::New);
    created->SetName("Trial");
    created->SetKind(DestinationKind::LocalFolder);
    created->SetRootPath(Path::ToUtf8(root));
    created->SetExportRoms(true);
    created->SetExportBios(true);
    created->SetExportMedia(true);
    created->SetKeepDeviceState(true);
    Destination* destination = created.get();
    REQUIRE(destinations->AddChild(std::move(created)).has_value());

    // The snapshot on its own, timed (the plan below takes its own): what the games publish, by origin kind and canvas size.
    const auto snapshotStart = std::chrono::steady_clock::now();
    std::expected<ExportSnapshot, Error> snapshot = ExportSnapshotBuilder::Build(document, RequestFor(*destination, ExportMode::Everything), *table);
    const double snapshotSeconds = Since(snapshotStart);
    REQUIRE_MESSAGE(snapshot.has_value(), (snapshot ? "" : snapshot.error().ToString()));
    const PublishedCounts published = CountPublished(*snapshot);
    std::printf("RETRO_REAL_EXPORT snapshot %.2f s: publishes %zu cache file(s), %zu file(s) used in place, %zu composed mix picture(s); %zu snapshot problem(s)\n", snapshotSeconds,
                published.cacheFiles, published.placeFiles, published.composed, snapshot->problems.size());
    for (const auto& [canvas, count] : published.canvases)
        std::printf("  composed at %d x %d: %zu\n", canvas.first, canvas.second, count);
    std::fflush(stdout);

    // The source ROM folders, listed before (read only): <folder source>/<system> for each chosen system.
    std::vector<fs::path> sourceFolders;
    auto planned = ExportService::Plan(document, RequestFor(*destination, ExportMode::Everything), *table);
    REQUIRE_MESSAGE(planned.has_value(), (planned ? "" : planned.error().ToString()));
    for (const ImportSourceInfo& source : planned->sources)
    {
        if (source.isImage)
            continue;
        for (const RetroSystem* system : chosen)
        {
            // A Batocera share keeps its systems in <share>/roms/<system>.
            for (const fs::path& folder : {source.location / "roms" / system->Name(), source.location / system->Name()})
            {
                if (fs::is_directory(folder))
                {
                    sourceFolders.push_back(folder);
                    break;
                }
            }
        }
    }
    Listing before;
    for (const fs::path& folder : sourceFolders)
    {
        const Listing one = List(folder);
        before.files += one.files;
        before.bytes += one.bytes;
    }
    std::printf("RETRO_REAL_EXPORT source ROM folders listed: %zu folder(s), %zu files, %s\n", sourceFolders.size(), before.files, Mb(before.bytes).c_str());

    PrintPlan("first plan", *planned);
    std::printf("RETRO_REAL_EXPORT peak working set after the plan %.0f MB\n", PeakMegabytes());
    if (planned->bytesToCopy > capBytes)
    {
        std::printf("RETRO_REAL_EXPORT the plan writes %s, more than the cap: nothing was written\n", Mb(planned->bytesToCopy).c_str());
        return;
    }

    // Everything.
    const ExportRunResult first = ExportService::Execute(std::move(*planned));
    PrintResult("Everything", first);
    CHECK_FALSE(first.failed);
    CHECK_FALSE(first.cancelled);
    CHECK(first.error.empty());
    CheckFolderAgainstManifest(root);

    // A second plan has nothing to do.
    auto second = ExportService::Plan(document, RequestFor(*destination, ExportMode::Everything), *table);
    REQUIRE_MESSAGE(second.has_value(), (second ? "" : second.error().ToString()));
    PrintPlan("second plan", *second);
    CHECK(second->added == 0);
    CHECK(second->replaced == 0);
    CHECK(second->removed == 0);
    CHECK(second->conflicts == 0);
    CHECK(second->IsEmpty());

    // Exclude a handful of games with files; Export Data takes their files and entries away and nothing else.
    std::vector<RetroGame*> dropped;
    for (RetroSystem* system : chosen)
    {
        std::size_t seen = 0;
        for (const auto& child : system->Children())
        {
            auto* game = dynamic_cast<RetroGame*>(child.get());
            if (game != nullptr && game->IsIncluded() && !game->RomPath().empty() && (++seen % 40) == 0 && dropped.size() < 6)
                dropped.push_back(game);
        }
    }
    for (RetroGame* game : dropped)
        game->SetIsIncluded(false);
    std::printf("RETRO_REAL_EXPORT excluded %zu game(s) in memory\n", dropped.size());
    const std::size_t manifestBefore = ExportManifest::Load(root)->Count();
    auto changes = ExportService::Plan(document, RequestFor(*destination, ExportMode::Everything), *table);
    REQUIRE_MESSAGE(changes.has_value(), (changes ? "" : changes.error().ToString()));
    PrintPlan("exclusion plan", *changes);
    CHECK(changes->added == 0);
    CHECK(changes->replaced == 0);
    CHECK(changes->conflicts == 0);
    if (!dropped.empty())
        CHECK(changes->removed >= dropped.size());
    const ExportRunResult changed = ExportService::Execute(std::move(*changes));
    PrintResult("exclusion export", changed);
    CHECK_FALSE(changed.failed);
    CHECK(changed.entriesRemoved == dropped.size());
    CHECK(changed.added == 0);
    // Replacing a game list leaves its backup (a manifest file too): nothing else is added.
    const std::size_t manifestAfter = ExportManifest::Load(root)->Count();
    CHECK(manifestAfter + changed.removed >= manifestBefore);
    CHECK(manifestAfter + changed.removed <= manifestBefore + changed.gameListsWritten);
    CheckFolderAgainstManifest(root);

    // Game lists only: nothing changed, so nothing is written.
    const ExportRunResult lists = ExportService::Run(document, RequestFor(*destination, ExportMode::GamelistsOnly), *table).value_or(ExportRunResult{});
    PrintResult("GamelistsOnly", lists);
    CHECK(lists.gameListsWritten == 0);
    CHECK(lists.added == 0);
    CHECK(lists.removed == 0);

    // Put the dropped games back and finish with a complete export of the scope (the folder is left whole).
    for (RetroGame* game : dropped)
        game->SetIsIncluded(true);
    const std::expected<ExportRunResult, Error> restored = ExportService::Run(document, RequestFor(*destination, ExportMode::Everything), *table);
    REQUIRE_MESSAGE(restored.has_value(), (restored ? "" : restored.error().ToString()));
    PrintResult("Everything again (the dropped games back)", *restored);
    CHECK_FALSE(restored->failed);
    CheckFolderAgainstManifest(root);
    const auto finalPlan = ExportService::Plan(document, RequestFor(*destination, ExportMode::Everything), *table);
    REQUIRE(finalPlan.has_value());
    CHECK(finalPlan->IsEmpty());

    CheckPublished(root, *snapshot, 25);
    for (const RetroSystem* system : chosen)
        CheckGameList(root, system->Name(), IncludedGames(*system));

    // The sources were only read.
    Listing after;
    for (const fs::path& folder : sourceFolders)
    {
        const Listing one = List(folder);
        after.files += one.files;
        after.bytes += one.bytes;
    }
    std::printf("RETRO_REAL_EXPORT source ROM folders after: %zu files, %s (before: %zu files, %s)\n", after.files, Mb(after.bytes).c_str(), before.files, Mb(before.bytes).c_str());
    CHECK(after.files == before.files);
    CHECK(after.bytes == before.bytes);
    std::printf("RETRO_REAL_EXPORT peak working set at the end %.0f MB\n", PeakMegabytes());
    std::fflush(stdout);
}
