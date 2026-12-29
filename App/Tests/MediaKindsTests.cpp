#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>

#include "Scraper/Media/MediaKinds.h"
#include "Scraper/Scrape/ScrapeFileCheck.h"

using namespace RetroManager;

TEST_CASE("MediaKinds tells pictures, videos and manuals apart")
{
    CHECK(MediaKinds::Of(GameImageMediaType::BoxFront) == MediaKind::Picture);
    CHECK(MediaKinds::Of(GameImageMediaType::Icon) == MediaKind::Picture);
    CHECK(MediaKinds::Of(GameImageMediaType::Video) == MediaKind::Video);
    CHECK(MediaKinds::Of(GameImageMediaType::VideoNormalized) == MediaKind::Video);
    CHECK(MediaKinds::Of(GameImageMediaType::Manual) == MediaKind::Document);
    // Every type before the appended ones is a picture.
    for (int i = 0; i <= static_cast<int>(GameImageMediaType::Icon); ++i)
        CHECK(MediaKinds::IsPicture(static_cast<GameImageMediaType>(i)));
    CHECK(MediaKinds::IsFile(GameImageMediaType::Manual));
    CHECK(MediaKinds::DefaultExtension(GameImageMediaType::Video) == "mp4");
    CHECK(MediaKinds::DefaultExtension(GameImageMediaType::Manual) == "pdf");
    CHECK(MediaKinds::AllowsExtension(GameImageMediaType::Video, "webm"));
    CHECK_FALSE(MediaKinds::AllowsExtension(GameImageMediaType::Video, "pdf"));
    CHECK(MediaKinds::AllowsExtension(GameImageMediaType::Manual, "pdf"));
    CHECK(MediaKinds::DefaultTag(GameImageMediaType::Video) == "video");
    CHECK(MediaKinds::DefaultTag(GameImageMediaType::Manual) == "manual");
    CHECK(MediaKinds::DefaultTag(GameImageMediaType::BoxFront).empty());
    CHECK(MediaKinds::OfExtension("mp4") == MediaKind::Video);
    CHECK(MediaKinds::OfExtension("pdf") == MediaKind::Document);
    CHECK(MediaKinds::OfExtension("png") == MediaKind::Picture);
    CHECK(MediaKinds::OfFile("D:/Example/Video.mp4") == MediaKind::Video);
    CHECK(MediaKinds::ExtensionText("D:/Example/Manual.pdf") == "PDF");
}

TEST_CASE("A slot of a video or manual ignores the LaunchBox and Pixelcade source whatever its source says")
{
    for (const ImageSource source : {ImageSource::LaunchBoxOnly, ImageSource::LaunchBoxFirst, ImageSource::ScreenScraperFirst, ImageSource::ScreenScraperOnly})
    {
        CHECK(MediaKinds::EffectiveSource(GameImageMediaType::Video, source) == ImageSource::ScreenScraperOnly);
        CHECK(MediaKinds::EffectiveSource(GameImageMediaType::Manual, source) == ImageSource::ScreenScraperOnly);
        CHECK(MediaKinds::EffectiveSource(GameImageMediaType::BoxFront, source) == source);
    }
}

TEST_CASE("ScrapeFileCheck accepts files by their leading bytes")
{
    const std::string mp4("\0\0\0\x18" "ftypmp42\0\0\0\0", 16);
    CHECK(ScrapeFileCheck::LooksValid(MediaKind::Video, mp4));
    CHECK(ScrapeFileCheck::LooksValid(MediaKind::Video, std::string("\x1A\x45\xDF\xA3" "webmwebmwebm", 16)));
    CHECK_FALSE(ScrapeFileCheck::LooksValid(MediaKind::Video, "%PDF-1.4 not a video"));
    CHECK_FALSE(ScrapeFileCheck::LooksValid(MediaKind::Video, "<html>Error</html> page"));
    CHECK(ScrapeFileCheck::LooksValid(MediaKind::Document, "%PDF-1.7\n%made up"));
    CHECK_FALSE(ScrapeFileCheck::LooksValid(MediaKind::Document, mp4));
    CHECK_FALSE(ScrapeFileCheck::LooksValid(MediaKind::Document, ""));
}

TEST_CASE("ScrapeFileCheck checks a file on disk: it must exist, have a size and start right")
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "RetroManagerTests_FileCheck";
    std::filesystem::create_directories(folder);
    const auto write = [&](const char* name, const std::string& bytes) {
        std::ofstream(folder / name, std::ios::binary) << bytes;
        return folder / name;
    };
    std::uint64_t size = 0;
    CHECK(ScrapeFileCheck::FileLooksValid(MediaKind::Document, write("a.pdf", "%PDF-1.4\nmade up"), size));
    CHECK(size == 16);
    CHECK_FALSE(ScrapeFileCheck::FileLooksValid(MediaKind::Document, write("b.pdf", ""), size));
    CHECK_FALSE(ScrapeFileCheck::FileLooksValid(MediaKind::Document, folder / "missing.pdf", size));
    CHECK_FALSE(ScrapeFileCheck::FileLooksValid(MediaKind::Video, write("c.mp4", "%PDF-1.4\nmade up"), size));
    std::filesystem::remove_all(folder);
}