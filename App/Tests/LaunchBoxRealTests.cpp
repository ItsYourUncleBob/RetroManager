// Optional tests with the real LaunchBox data. Without their environment variables they return at once and print nothing.
//
// RETRO_REAL_SCRAPE_CACHE (a scrape cache root whose LaunchBox folder holds Metadata.xml): the index is built from that folder, read only,
// saved to a temporary folder (never into the root), loaded again, and checked for basic sanity; sizes and times are printed. The optional
// RETRO_REAL_LAUNCHBOX_PROBES lists games to resolve, "system id=Game name" separated by ';' (for an arcade system "system id=rom name=Game name"),
// and the counts found are printed (names stay out of this file). RETRO_REAL_LAUNCHBOX_INDEX_OUT (a file path) also receives a copy of the saved index.
//
// RETRO_REAL_LAUNCHBOX_DOWNLOAD=1 with RETRO_REAL_LAUNCHBOX_FOLDER (an empty or new scratch folder): downloads the real dump ONCE into the
// folder (a folder that already holds Metadata.xml is not downloaded into again), unpacks it, builds the index there, and downloads one image.

// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

#include "GDWinHttpClient.h"
#include "GameNames/LaunchBoxIndexStore.h"
#include "Scraper/LaunchBox/LaunchBoxDownloader.h"
#include "Scraper/LaunchBox/LaunchBoxFiles.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexBuilder.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexStore.h"
#include "Scraper/LaunchBox/LaunchBoxImageUrl.h"
#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Support/TestFolder.h"
#include "Systems/RetroSystemTable.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

using Clock = std::chrono::steady_clock;

double Seconds(Clock::time_point start)
{
    return std::chrono::duration<double>(Clock::now() - start).count();
}

double PeakWorkingSetMegabytes()
{
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb = sizeof(counters);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
        return 0.0;
    return static_cast<double>(counters.PeakWorkingSetSize) / (1024.0 * 1024.0);
}

double WorkingSetMegabytes()
{
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb = sizeof(counters);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
        return 0.0;
    return static_cast<double>(counters.WorkingSetSize) / (1024.0 * 1024.0);
}

std::string Env(const char* name)
{
    char buffer[4096];
    const DWORD length = GetEnvironmentVariableA(name, buffer, sizeof(buffer));
    return length == 0 || length >= sizeof(buffer) ? std::string() : std::string(buffer, length);
}

std::vector<std::string> Split(const std::string& text, char separator)
{
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= text.size())
    {
        const std::size_t end = text.find(separator, start);
        parts.push_back(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    return parts;
}

// Resolves the games of RETRO_REAL_LAUNCHBOX_PROBES and prints counts (never the names).
void RunProbes(const LaunchBoxResolver& resolver)
{
    const std::string probes = Env("RETRO_REAL_LAUNCHBOX_PROBES");
    if (probes.empty())
        return;
    const std::filesystem::path assets = RETRO_ASSETS_DIR;
    const auto table = RetroSystemTable::Load(assets / "Data" / "Systems.json");
    REQUIRE(table.has_value());
    int number = 0;
    for (const std::string& probe : Split(probes, ';'))
    {
        const std::vector<std::string> parts = Split(probe, '=');
        if (parts.size() < 2)
            continue;
        const RetroSystemInfo* system = table->Find(parts[0]);
        if (system == nullptr)
            continue;
        ++number;
        const bool arcade = parts.size() >= 3;
        const std::string rom = arcade ? parts[1] : std::string();
        const std::string name = arcade ? parts[2] : parts[1];
        const LaunchBoxRequest base = LaunchBoxRequest::For(*system, name, rom, GameImageMediaType::BoxFront, {RegionEnum::NorthAmerica, RegionEnum::World});
        const std::int32_t id = resolver.FindDatabaseId(base);
        std::printf("probe %d (%s): id %s", number, system->id.c_str(), id != 0 ? "found" : "NOT found");
        for (const GameImageMediaType type : {GameImageMediaType::BoxFront, GameImageMediaType::Screenshot, GameImageMediaType::ClearLogo, GameImageMediaType::Marquee})
        {
            LaunchBoxRequest request = base;
            request.mediaType = type;
            std::printf("; type %d: %zu images, best %s", static_cast<int>(type), resolver.ResolveAll(request).size(), resolver.Resolve(request) ? "yes" : "no");
        }
        std::printf("\n");
    }
    std::fflush(stdout);
}

} // namespace

TEST_CASE("The LaunchBox image index builds from the real data, read only (only with RETRO_REAL_SCRAPE_CACHE)")
{
    const std::string root = Env("RETRO_REAL_SCRAPE_CACHE");
    if (root.empty())
        return;
    const std::filesystem::path folder = LaunchBoxFiles::FolderOf(std::filesystem::path(root));
    REQUIRE(std::filesystem::is_regular_file(folder / LaunchBoxFiles::MetadataFile));
    TestFolder temp("LbRealIndex");
    const std::filesystem::path indexFile = temp.Path() / LaunchBoxFiles::IndexFile;

    LaunchBoxImageIndexStore::Clear();
    LaunchBoxIndexStore::Clear();
    const double before = WorkingSetMegabytes();
    LaunchBoxProgress progress;
    Clock::time_point start = Clock::now();
    auto built = LaunchBoxImageIndexBuilder::Build(folder, nullptr, &progress);
    const double buildSeconds = Seconds(start);
    REQUIRE_MESSAGE(built.has_value(), (built ? "" : built.error().ToString()));
    const double peak = PeakWorkingSetMegabytes();
    const double afterBuild = WorkingSetMegabytes();
    const std::shared_ptr<const LaunchBoxImageIndex> index = built->images;
    std::printf("LaunchBox build (both indexes, one pass): %.1f s; peak working set %.0f MB; working set before %.0f MB, after %.0f MB\n", buildSeconds, peak, before,
                afterBuild);
    std::printf("  name index: %zu games, %zu name keys, %zu arcade files\n", built->names->GameCount(), built->names->NameKeyCount(), built->names->ArcadeFileCount());
    std::printf("  image index: %zu name keys, %zu arcade ROM names, %zu images of %zu games, %zu types, %zu regions\n", index->GameKeyCount(), index->ArcadeRomCount(),
                index->ImageCount(), index->GamesWithImagesCount(), index->TypeNames().size(), index->RegionNames().size());

    start = Clock::now();
    REQUIRE(index->Save(indexFile).has_value());
    const double saveSeconds = Seconds(start);
    std::printf("  index file: %.1f MB, saved in %.2f s\n", static_cast<double>(std::filesystem::file_size(indexFile)) / (1024.0 * 1024.0), saveSeconds);

    // RETRO_REAL_LAUNCHBOX_INDEX_OUT (optional): a copy of the saved index file, for comparing it with the old tool's index outside this test.
    const std::string copyTo = Env("RETRO_REAL_LAUNCHBOX_INDEX_OUT");
    if (!copyTo.empty())
        std::filesystem::copy_file(indexFile, copyTo, std::filesystem::copy_options::overwrite_existing);

    built.value() = {};
    start = Clock::now();
    const LaunchBoxFiles::Stamp stamp = LaunchBoxFiles::StampOf(folder);
    const double beforeLoad = WorkingSetMegabytes();
    auto loaded = LaunchBoxImageIndex::Load(indexFile, &stamp);
    const double loadSeconds = Seconds(start);
    REQUIRE_MESSAGE(loaded.has_value(), (loaded ? "" : loaded.error().ToString()));
    std::printf("  load: %.3f s; working set grew by %.0f MB\n", loadSeconds, WorkingSetMegabytes() - beforeLoad);

    CHECK((*loaded)->GameKeyCount() == index->GameKeyCount());
    CHECK((*loaded)->ImageCount() == index->ImageCount());
    CHECK((*loaded)->ArcadeRomCount() == index->ArcadeRomCount());
    CHECK(index->GameKeyCount() > 10000);
    CHECK(index->ImageCount() > 10000);
    CHECK(index->GamesWithImagesCount() > 1000);
    CHECK(index->TypeNames().size() > 10);
    CHECK(index->TypeNames().size() < 255);
    CHECK(index->FindType("Box - Front") >= 0);
    CHECK(index->FindType("Clear Logo") >= 0);

    // Every image record of the loaded index reads back as the built one does.
    std::size_t mismatches = 0;
    std::size_t crcs = 0;
    for (std::int32_t id = 1; id < 400000; id += 7)
    {
        const auto a = index->ImagesOf(id);
        const auto b = (*loaded)->ImagesOf(id);
        if (a.size() != b.size())
        {
            ++mismatches;
            continue;
        }
        for (std::size_t i = 0; i < a.size(); ++i)
        {
            if (index->FileName(a[i]) != (*loaded)->FileName(b[i]) || index->TypeName(a[i]) != (*loaded)->TypeName(b[i]) ||
                index->RegionName(a[i]) != (*loaded)->RegionName(b[i]) || a[i].crc != b[i].crc)
                ++mismatches;
            if ((a[i].flags & LaunchBoxImageIndex::HasCrcFlag) != 0)
                ++crcs;
        }
    }
    CHECK(mismatches == 0);
    CHECK(crcs > 0);

    // The same through the store: the saved file is current, so it is loaded, not built.
    LaunchBoxImageIndexStore::Clear();
    start = Clock::now();
    const auto got = LaunchBoxImageIndexStore::Get(folder, indexFile, nullptr, nullptr);
    REQUIRE(got.has_value());
    CHECK(got->source == LaunchBoxImageIndexStore::Source::Loaded);
    std::printf("  store Get (index file current): %.3f s\n", Seconds(start));

    RunProbes(LaunchBoxResolver(*loaded, {RegionEnum::NorthAmerica, RegionEnum::World}));
    LaunchBoxImageIndexStore::Clear();
    LaunchBoxIndexStore::Clear();
}

TEST_CASE("The real LaunchBox dump downloads, unpacks and indexes, and one image downloads (only with RETRO_REAL_LAUNCHBOX_DOWNLOAD=1)")
{
    if (Env("RETRO_REAL_LAUNCHBOX_DOWNLOAD") != "1")
        return;
    const std::string folderText = Env("RETRO_REAL_LAUNCHBOX_FOLDER");
    REQUIRE_MESSAGE(!folderText.empty(), "RETRO_REAL_LAUNCHBOX_FOLDER must name a scratch folder");
    const std::filesystem::path folder = folderText;
    GenericData::GDWinHttpClient client;

    if (LaunchBoxFiles::StatusOf(folder).usable)
        std::printf("RETRO_REAL_LAUNCHBOX_DOWNLOAD: the folder already holds Metadata.xml; the dump is not downloaded again\n");
    else
    {
        LaunchBoxProgress progress;
        const Clock::time_point start = Clock::now();
        const auto result = LaunchBoxDownloader::Download(client, folder, &progress, nullptr);
        if (!result)
        {
            std::printf("RETRO_REAL_LAUNCHBOX_DOWNLOAD: the download failed: %s\n", result.error().ToString().c_str());
            std::fflush(stdout);
        }
        REQUIRE_MESSAGE(result.has_value(), (result ? "" : result.error().ToString()));
        std::printf("RETRO_REAL_LAUNCHBOX_DOWNLOAD: %.1f MB downloaded and unpacked in %.1f s\n", static_cast<double>(result->zipBytes) / (1024.0 * 1024.0), Seconds(start));
        for (const std::string& name : result->unpacked)
            std::printf("  %s: %.1f MB\n", name.c_str(), static_cast<double>(std::filesystem::file_size(folder / name)) / (1024.0 * 1024.0));
    }
    std::fflush(stdout);

    LaunchBoxImageIndexStore::Clear();
    LaunchBoxIndexStore::Clear();
    const Clock::time_point start = Clock::now();
    const auto got = LaunchBoxImageIndexStore::Get(folder, LaunchBoxImageIndexStore::IndexFileOf(folder), nullptr, nullptr);
    REQUIRE_MESSAGE(got.has_value(), (got ? "" : got.error().ToString()));
    std::printf("  the unpacked files parse: %zu name keys, %zu images of %zu games, %zu arcade ROM names (%.1f s)\n", got->index->GameKeyCount(), got->index->ImageCount(),
                got->index->GamesWithImagesCount(), got->index->ArcadeRomCount(), Seconds(start));
    CHECK(got->index->ImageCount() > 10000);

    // One image: the first game that has a front box.
    const LaunchBoxResolver resolver(got->index, {RegionEnum::NorthAmerica, RegionEnum::World});
    const int boxType = got->index->FindType("Box - Front");
    REQUIRE(boxType >= 0);
    for (std::int32_t id = 1; id < 3000; ++id)
    {
        for (const LaunchBoxImageIndex::Image& image : got->index->ImagesOf(id))
        {
            if (image.type != boxType)
                continue;
            LaunchBoxCandidate candidate;
            candidate.fileName = std::string(got->index->FileName(image));
            candidate.url = LaunchBoxImageUrl::Build(candidate.fileName);
            const std::string extension = std::filesystem::path(candidate.fileName).extension().string();
            const std::filesystem::path file = folder / ("probe-image" + extension);
            GenericData::GDHttpRequest request;
            request.url = candidate.url;
            request.userAgent = LaunchBoxFiles::UserAgent;
            const auto response = client.Download(request, file, nullptr, nullptr);
            REQUIRE_MESSAGE(response.has_value(), (response ? "" : response.error().ToString()));
            REQUIRE(response->status == 200);
            std::ifstream in(file, std::ios::binary);
            unsigned char head[8] = {};
            in.read(reinterpret_cast<char*>(head), 8);
            const bool png = head[0] == 0x89 && head[1] == 'P' && head[2] == 'N' && head[3] == 'G';
            const bool jpeg = head[0] == 0xFF && head[1] == 0xD8 && head[2] == 0xFF;
            std::printf("  image download: %s, %llu bytes, %s\n", extension.c_str(), static_cast<unsigned long long>(std::filesystem::file_size(file)),
                        png ? "valid PNG signature" : (jpeg ? "valid JPEG signature" : "NOT a PNG or JPEG"));
            std::fflush(stdout);
            CHECK((png || jpeg));
            return;
        }
    }
    FAIL("no front box image among the first game ids");
}
