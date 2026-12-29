// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <filesystem>
#include <fstream>

#include "Scraper/Media/MediaKinds.h"
#include "Scraper/Scrape/ScrapeProgressState.h"
#include "Scraper/Scrape/ScrapeReport.h"
#include "Support/TestScreenScraperAnswers.h"
#include "Support/TestScrapeFixture.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

namespace
{

// Tiny made-up files with the right first bytes (an MP4 "ftyp" box, a PDF header).
std::string VideoBytes(std::size_t size)
{
    std::string bytes("\0\0\0\x18" "ftypmp42\0\0\0\0mp42isom", 24);
    bytes.resize(size, 'v');
    return bytes;
}

std::string ManualBytes(std::size_t size)
{
    std::string bytes = "%PDF-1.4\n% made-up manual\n";
    bytes.resize(size, 'm');
    return bytes;
}

std::size_t FilesWithPartSuffix(const fs::path& folder)
{
    std::size_t count = 0;
    std::error_code ec;
    if (!fs::exists(folder, ec))
        return 0;
    for (const auto& entry : fs::recursive_directory_iterator(folder))
        if (entry.is_regular_file() && entry.path().extension() == ".part")
            ++count;
    return count;
}

std::size_t FilesNamed(const fs::path& folder, const std::string& stem)
{
    std::size_t count = 0;
    std::error_code ec;
    if (!fs::exists(folder, ec))
        return 0;
    for (const auto& entry : fs::recursive_directory_iterator(folder))
        if (entry.is_regular_file() && entry.path().stem().string() == stem)
            ++count;
    return count;
}

struct FileFixture : TestScrapeFixture
{
    explicit FileFixture(const std::string& name, ImageSource source = ImageSource::ScreenScraperOnly) : TestScrapeFixture(name)
    {
        AddGame("Zeta Quest");
        video = AddSlot("Video", GameImageMediaType::Video, source);
        manual = AddSlot("Manual", GameImageMediaType::Manual, source);
        NoLaunchBox();
        UseScreenScraper();
        RouteScreenScraperAnswers();
    }
    void Answers(const std::string& videoSize, const std::string& manualSize)
    {
        http.Route("jeuInfos.php", TestScrapeHttp::Answer(200, TestScreenScraperAnswers::GameInfoWithFiles(videoSize, manualSize)));
        http.Route("mediaManuelJeu.php", TestScrapeHttp::Answer(200, ManualBytes(6000)));
        http.Route("media=video", TestScrapeHttp::Answer(200, VideoBytes(20000)));
    }
    ScraperGameMediaConfig* video = nullptr;
    ScraperGameMediaConfig* manual = nullptr;
};

} // namespace

TEST_CASE("A video and a manual slot are streamed into the cache, validated by their first bytes and recorded without a size in pixels")
{
    FileFixture fixture("ScrapeFiles");
    fixture.Answers("20000", "6000");
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    CHECK(TestScrapeFixture::Count(run, ScrapeOutcome::Downloaded) == 2);
    const ScrapeSlotResult* video = TestScrapeFixture::Find(run, "Zeta Quest", "Video");
    const ScrapeSlotResult* manual = TestScrapeFixture::Find(run, "Zeta Quest", "Manual");
    REQUIRE(video != nullptr);
    REQUIRE(manual != nullptr);
    REQUIRE(video->hasRecord);
    REQUIRE(manual->hasRecord);
    CHECK(video->record.mediaType == static_cast<std::int32_t>(GameImageMediaType::Video));
    CHECK(manual->record.mediaType == static_cast<std::int32_t>(GameImageMediaType::Manual));
    CHECK(video->record.fileSize == 20000);
    CHECK(manual->record.fileSize == 6000);
    CHECK(video->record.imageWidth == 0);
    CHECK(video->record.imageHeight == 0);
    CHECK(manual->record.imageWidth == 0);
    CHECK(video->record.Source() == MediaSource::ScreenScraper);
    CHECK(video->record.storageLocation.text.ends_with("/Video.mp4"));
    CHECK(manual->record.storageLocation.text.ends_with("/Manual.pdf"));
    CHECK(fs::file_size(fixture.cacheRoot / "snes" / video->record.storageLocation.text) == 20000);
    CHECK(fs::file_size(fixture.cacheRoot / "snes" / manual->record.storageLocation.text) == 6000);
    CHECK(FilesWithPartSuffix(fixture.cacheRoot) == 0);
    // The manual comes from its own endpoint.
    CHECK(fixture.http.Count("mediaManuelJeu.php") == 1);
    CHECK(fixture.http.Count("media=video") >= 1);
    // The counts keep the files apart from the pictures.
    CHECK(run.counts.videosDownloaded == 1);
    CHECK(run.counts.manualsDownloaded == 1);
    CHECK(run.counts.videoBytes == 20000);
    CHECK(run.counts.manualBytes == 6000);
    CHECK(run.counts.bytesDownloaded == 0);
    CHECK(ScrapeReport::Text(run, "Example", "now").find("1 video(s) (20000 bytes), 1 manual(s) (6000 bytes)") != std::string::npos);

    // The next run finds both in the cache and asks for nothing.
    fixture.http.Clear();
    const ScrapeRunResult again = fixture.Run(fixture.Snapshot());
    CHECK(fixture.http.Count("mediaManuelJeu.php") == 0);
    CHECK(fixture.http.Count("media=video") == 0);
    CHECK(again.counts.videosDownloaded == 0);
}

TEST_CASE("A video slot ignores LaunchBox whatever its source says")
{
    FileFixture fixture("ScrapeFilesLaunchBox", ImageSource::LaunchBoxOnly);
    fixture.Answers("20000", "6000");
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    CHECK(TestScrapeFixture::Count(run, ScrapeOutcome::Downloaded) == 2);
    CHECK(fixture.http.Count("images.launchbox-app.com") == 0);
}

TEST_CASE("A file larger than the limit is skipped before it is asked for, and the report says so")
{
    FileFixture fixture("ScrapeFilesOverStated");
    fixture.config->SetMaxVideoOrManualMegabytes(1);
    fixture.Answers("3000000", "6000");
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    CHECK(TestScrapeFixture::Count(run, ScrapeOutcome::Downloaded) == 1);
    CHECK(TestScrapeFixture::Count(run, ScrapeOutcome::NotFound) == 1);
    CHECK(run.counts.filesOverLimit == 1);
    CHECK(fixture.http.Count("media=video") == 0);
    bool noted = false;
    for (const std::string& note : run.notes)
        noted = noted || note.find("larger than the limit") != std::string::npos;
    CHECK(noted);
    CHECK(ScrapeReport::Text(run, "Example", "now").find("1 skipped as larger than the limit") != std::string::npos);
    CHECK(FilesWithPartSuffix(fixture.cacheRoot) == 0);
}

TEST_CASE("A file whose size the answer does not state is stopped when it passes the limit and leaves no file")
{
    FileFixture fixture("ScrapeFilesOverUnstated");
    fixture.config->SetMaxVideoOrManualMegabytes(1);
    fixture.Answers("", "6000");
    fixture.http.Route("media=video", TestScrapeHttp::Answer(200, VideoBytes(1100 * 1024)));
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    CHECK(run.counts.filesOverLimit == 1);
    CHECK(run.counts.videosDownloaded == 0);
    CHECK(FilesWithPartSuffix(fixture.cacheRoot) == 0);
    const ScrapeSlotResult* video = TestScrapeFixture::Find(run, "Zeta Quest", "Video");
    REQUIRE(video != nullptr);
    CHECK_FALSE(video->hasRecord);
    // Nothing stays in the game's cache folder for the video; the manual is there.
    CHECK(FilesNamed(fixture.cacheRoot, "Video") == 0);
    CHECK(FilesNamed(fixture.cacheRoot, "Manual") == 1);
}

TEST_CASE("A limit of 0 means no limit")
{
    FileFixture fixture("ScrapeFilesNoLimit");
    fixture.config->SetMaxVideoOrManualMegabytes(0);
    fixture.Answers("3000000", "6000");
    fixture.http.Route("media=video", TestScrapeHttp::Answer(200, VideoBytes(1100 * 1024)));
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    CHECK(run.counts.filesOverLimit == 0);
    CHECK(run.counts.videosDownloaded == 1);
    CHECK(run.counts.videoBytes == 1100 * 1024);
}

TEST_CASE("A video cancelled in the middle of the file leaves no part file and no record")
{
    FileFixture fixture("ScrapeFilesCancel");
    fixture.Answers("20000", "6000");
    std::atomic<bool> cancel{false};
    fixture.http.CancelDownloadAfterBytes(8192, &cancel);
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot(), 1, &cancel);
    CHECK(run.counts.videosDownloaded == 0);
    CHECK(FilesWithPartSuffix(fixture.cacheRoot) == 0);
    CHECK(fixture.RecordsOnDisk() == 0);
    const ScrapeSlotResult* video = TestScrapeFixture::Find(run, "Zeta Quest", "Video");
    if (video != nullptr)
        CHECK_FALSE(video->hasRecord);
}

TEST_CASE("A failed or invalid download leaves no file and the slot stays empty")
{
    SUBCASE("The network fails")
    {
        FileFixture fixture("ScrapeFilesFail");
        fixture.Answers("20000", "6000");
        fixture.http.Route("media=video", TestScrapeHttp::Fail("the connection was reset"));
        const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
        const ScrapeSlotResult* video = TestScrapeFixture::Find(run, "Zeta Quest", "Video");
        REQUIRE(video != nullptr);
        CHECK_FALSE(video->hasRecord);
        CHECK(FilesWithPartSuffix(fixture.cacheRoot) == 0);
        CHECK(TestScrapeFixture::Count(run, ScrapeOutcome::Downloaded) == 1); // the manual
    }
    SUBCASE("The answer is not a video")
    {
        FileFixture fixture("ScrapeFilesNotVideo");
        fixture.Answers("20000", "6000");
        fixture.http.Route("media=video", TestScrapeHttp::Answer(200, std::string(5000, 'x')));
        const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
        const ScrapeSlotResult* video = TestScrapeFixture::Find(run, "Zeta Quest", "Video");
        REQUIRE(video != nullptr);
        CHECK_FALSE(video->hasRecord);
        CHECK(FilesWithPartSuffix(fixture.cacheRoot) == 0);
        CHECK(FilesNamed(fixture.cacheRoot, "Video") == 0); // the rejected file was removed
    }
    SUBCASE("The answer is a picture where a manual was asked for")
    {
        FileFixture fixture("ScrapeFilesNotManual");
        fixture.Answers("20000", "6000");
        fixture.http.Route("mediaManuelJeu.php", TestScrapeHttp::Answer(200, VideoBytes(3000)));
        const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
        const ScrapeSlotResult* manual = TestScrapeFixture::Find(run, "Zeta Quest", "Manual");
        REQUIRE(manual != nullptr);
        CHECK_FALSE(manual->hasRecord);
    }
    SUBCASE("NOMEDIA")
    {
        FileFixture fixture("ScrapeFilesNoMedia");
        fixture.Answers("20000", "6000");
        fixture.http.Route("media=video", TestScrapeHttp::Answer(200, "NOMEDIA"));
        const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
        const ScrapeSlotResult* video = TestScrapeFixture::Find(run, "Zeta Quest", "Video");
        REQUIRE(video != nullptr);
        CHECK_FALSE(video->hasRecord);
        CHECK(FilesWithPartSuffix(fixture.cacheRoot) == 0);
    }
}

TEST_CASE("The progress state counts the bytes of videos and manuals apart from the pictures")
{
    ScrapeProgressState state;
    state.OnFileBytes(2048);
    CHECK(state.Get().fileBytes == 2048);
}