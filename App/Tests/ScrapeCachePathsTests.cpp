// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "Scraper/Cache/CachePlatforms.h"
#include "Scraper/Cache/CacheEnumNames.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Support/TestFolder.h"

using namespace RetroManager;
using RetroManagerTests::TestFolder;

namespace fs = std::filesystem;

TEST_CASE("FsSafe replaces what a Windows file name cannot hold")
{
    CHECK(ScrapeCachePaths::FsSafe("Example Quest") == "Example Quest");
    CHECK(ScrapeCachePaths::FsSafe("A/B\\C:D*E?F\"G<H>I|J") == "A_B_C_D_E_F_G_H_I_J");
    CHECK(ScrapeCachePaths::FsSafe("Example Quest 2: The Return...") == "Example Quest 2_ The Return");
    CHECK(ScrapeCachePaths::FsSafe("Trailing dots and spaces . . ") == "Trailing dots and spaces");
    CHECK(ScrapeCachePaths::FsSafe("") == "_");
    CHECK(ScrapeCachePaths::FsSafe("...") == "_");
    CHECK(ScrapeCachePaths::FsSafe("   ") == "_");
    CHECK(ScrapeCachePaths::FsSafe("..") == "_");
    CHECK(ScrapeCachePaths::FsSafe("?") == "_");
    CHECK(ScrapeCachePaths::FsSafe(".hidden") == ".hidden");
    CHECK(ScrapeCachePaths::FsSafe("Caf\xC3\xA9 \xF0\x9F\x8E\xAE") == "Caf\xC3\xA9 \xF0\x9F\x8E\xAE");
}

TEST_CASE("File extensions come from the format, then the URL, then png")
{
    CHECK(ScrapeCachePaths::FileExtension("JPG", "/media/a.png") == "jpg");
    CHECK(ScrapeCachePaths::FileExtension("", "/images/abc/Box-Front.JPG") == "jpg");
    CHECK(ScrapeCachePaths::FileExtension("", "/images/some.dir/noextension") == "png");
    CHECK(ScrapeCachePaths::FileExtension("", "") == "png");
    CHECK(ScrapeCachePaths::FileExtension("", "/a/b.tar.gz") == "gz");
}

TEST_CASE("The files of a cache are where the old tool puts them")
{
    const fs::path root = "D:/Example/cache";
    CHECK(ScrapeCachePaths::MediaCacheFile(root) == root / "MediaCache.dat");
    CHECK(ScrapeCachePaths::ScreenScraperFile(root, "snes") == root / "ScreenScraperCache" / "snes.dat");
    CHECK(ScrapeCachePaths::SystemFolder(root, "snes") == root / "snes");
}

TEST_CASE("Storage locations: numbering and overflow")
{
    TestFolder folder("CachePaths");
    const fs::path system = folder.Path() / "snes";
    CHECK(ScrapeCachePaths::AllocateStorageLocation(system, "Example Quest", "BoxFront", "png") == "Example Quest/BoxFront.png");
    fs::create_directories(system / "Example Quest");
    std::ofstream(system / "Example Quest" / "BoxFront.png").put('x');
    CHECK(ScrapeCachePaths::AllocateStorageLocation(system, "Example Quest", "BoxFront", "png") == "Example Quest/BoxFront_0001.png");
    // Another extension is another name.
    CHECK(ScrapeCachePaths::AllocateStorageLocation(system, "Example Quest", "BoxFront", "jpg") == "Example Quest/BoxFront.jpg");
    std::ofstream(system / "Example Quest" / "BoxFront_0001.png").put('x');
    std::ofstream(system / "Example Quest" / "BoxFront_0002.png").put('x');
    CHECK(ScrapeCachePaths::AllocateStorageLocation(system, "Example Quest", "BoxFront", "png") == "Example Quest/BoxFront_0003.png");
    // A gap is filled.
    fs::remove(system / "Example Quest" / "BoxFront_0001.png");
    CHECK(ScrapeCachePaths::AllocateStorageLocation(system, "Example Quest", "BoxFront", "png") == "Example Quest/BoxFront_0001.png");
    // System media.
    CHECK(ScrapeCachePaths::AllocateStorageLocation(system, ScrapeCachePaths::SystemMediaFolderName, "SystemLogo", "svg") == "_System/SystemLogo.svg");
}

TEST_CASE("After 9999 numbered files the name ends in _overflow")
{
    TestFolder folder("CachePathsOverflow");
    const fs::path system = folder.Path() / "snes";
    const fs::path game = system / "Example Quest";
    fs::create_directories(game);
    std::ofstream(game / "Screenshot.png").put('x');
    for (int i = 1; i <= 9999; ++i)
    {
        char name[64];
        std::snprintf(name, sizeof(name), "Screenshot_%04d.png", i);
        std::ofstream(game / name).put('x');
    }
    CHECK(ScrapeCachePaths::AllocateStorageLocation(system, "Example Quest", "Screenshot", "png") == "Example Quest/Screenshot_overflow.png");
}

TEST_CASE("Storage locations resolve under the system's folder, an absolute one is used in place")
{
    const fs::path root = "D:/Example/cache";
    CHECK(ScrapeCachePaths::ResolveStorageLocation(root, "snes", "Example Quest/BoxFront.png") == root / "snes" / "Example Quest" / "BoxFront.png");
    CHECK(ScrapeCachePaths::ResolveStorageLocation(root, "snes", "") == fs::path());
    CHECK(ScrapeCachePaths::ResolveStorageLocation(root, "", "a/b.png") == fs::path());
    CHECK(ScrapeCachePaths::ResolveStorageLocation(fs::path(), "snes", "a/b.png") == fs::path());
    CHECK(ScrapeCachePaths::ResolveStorageLocation(root, "snes", "E:/Example/own/logo.png") == fs::path("E:/Example/own/logo.png"));
    CHECK(ScrapeCachePaths::IsAbsoluteLocation("E:/x.png"));
    CHECK(ScrapeCachePaths::IsAbsoluteLocation("e:\\x.png"));
    CHECK(ScrapeCachePaths::IsAbsoluteLocation("//server/share/x.png"));
    CHECK(ScrapeCachePaths::IsAbsoluteLocation("/x.png"));
    CHECK_FALSE(ScrapeCachePaths::IsAbsoluteLocation("Example/x.png"));
    CHECK_FALSE(ScrapeCachePaths::IsAbsoluteLocation("E:x.png"));
    CHECK_FALSE(ScrapeCachePaths::IsAbsoluteLocation(""));
}

TEST_CASE("Platform integers map to system ids through the system table")
{
    const auto table = RetroSystemTable::Load(fs::path(RETRO_ASSETS_DIR) / "Data" / "Systems.json");
    REQUIRE(table.has_value());
    CHECK(CachePlatforms::SystemIdOf(*table, 21) == "snes");
    CHECK(CachePlatforms::SystemIdOf(*table, 17) == "nes");
    CHECK(CachePlatforms::PlatformOf(*table, "snes") == 21);
    CHECK(CachePlatforms::PlatformOf(*table, "gamecube") == 29);
    CHECK_FALSE(CachePlatforms::SystemIdOf(*table, 0).has_value());
    CHECK_FALSE(CachePlatforms::SystemIdOf(*table, 99999).has_value());
    CHECK_FALSE(CachePlatforms::SystemIdOf(*table, -4).has_value());
    CHECK_FALSE(CachePlatforms::PlatformOf(*table, "nosuchsystem").has_value());
    CHECK(CachePlatforms::Label(&*table, 21) == "snes");
    CHECK(CachePlatforms::Label(&*table, 99999) == "#99999");
    CHECK(CachePlatforms::Label(nullptr, 21) == "#21");
}

TEST_CASE("Enum integers have names; an unknown one is shown as a number")
{
    CHECK(CacheEnumNames::GameMediaType(5) == "BoxFront");
    CHECK(CacheEnumNames::GameMediaType(44) == "Icon");
    CHECK(CacheEnumNames::GameMediaType(45) == "Video");
    CHECK(CacheEnumNames::GameMediaType(46) == "VideoNormalized");
    CHECK(CacheEnumNames::GameMediaType(47) == "Manual");
    CHECK(CacheEnumNames::GameMediaType(777) == "#777");
    CHECK(CacheEnumNames::SystemMediaType(0) == "SystemLogo");
    CHECK(CacheEnumNames::Source(2) == "LaunchBox");
    CHECK(CacheEnumNames::Source(-1) == "#-1");
}
