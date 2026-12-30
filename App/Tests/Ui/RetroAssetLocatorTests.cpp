// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "Application/GDEAssetsLocator.h"
#include "RetroManager/RetroStartup.h"

using namespace GenericData;
using namespace RetroManager;

namespace
{
namespace fs = std::filesystem;

// A throw-away folder under the system temp directory, removed at the end of the test.
class TempFolder
{
public:
    TempFolder()
    {
        static std::atomic<int> counter {0};
        m_path = fs::temp_directory_path() / ("RetroAssetLocatorTests_" + std::to_string(counter.fetch_add(1)) + "_" +
                                              std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(m_path);
    }
    ~TempFolder()
    {
        std::error_code ec;
        fs::remove_all(m_path, ec);
    }
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;
    const fs::path& Path() const { return m_path; }

private:
    fs::path m_path;
};

// What the package script assembles beside the executable: the library's Assets (with Fonts) and the application's App/Assets (with Data).
void MakePackage(const fs::path& root)
{
    fs::create_directories(root / "Assets" / "Fonts");
    fs::create_directories(root / "App" / "Assets" / "Data");
    std::ofstream(root / "App" / "Assets" / "Data" / "Systems.json") << "{}";
}
} // namespace

TEST_SUITE("RetroAssetLocator")
{
    TEST_CASE("a package folder beside the executable wins over valid build-time folders")
    {
        TempFolder package;
        TempFolder source;
        MakePackage(package.Path());
        fs::create_directories(source.Path() / "Fonts");
        fs::create_directories(source.Path() / "App" / "Assets");
        const fs::path bin = package.Path(); // the executable sits in the package folder
        CHECK(GDEAssetsLocator::FindPreferring(bin, source.Path()) == package.Path() / "Assets");
        CHECK(GDEAssetsLocator::FindApplicationAssetsPreferring(bin, source.Path() / "App" / "Assets", RetroStartup::AssetsFolderName) ==
              package.Path() / "App" / "Assets");
    }

    TEST_CASE("the package folders are found when the build-time paths do not exist")
    {
        TempFolder package;
        MakePackage(package.Path());
        const fs::path missing = package.Path() / "NoSuchSourceTree";
        CHECK(GDEAssetsLocator::FindPreferring(package.Path(), missing / "Assets") == package.Path() / "Assets");
        CHECK(GDEAssetsLocator::FindApplicationAssetsPreferring(package.Path(), missing / "App" / "Assets", RetroStartup::AssetsFolderName) ==
              package.Path() / "App" / "Assets");
    }

    TEST_CASE("without a package the build-time folders are the fallback")
    {
        TempFolder lonely;
        TempFolder source;
        fs::create_directories(source.Path() / "Fonts");
        fs::create_directories(source.Path() / "App" / "Assets");
        CHECK(GDEAssetsLocator::FindPreferring(lonely.Path(), source.Path()) == source.Path());
        CHECK(GDEAssetsLocator::FindApplicationAssetsPreferring(lonely.Path(), source.Path() / "App" / "Assets", RetroStartup::AssetsFolderName) ==
              source.Path() / "App" / "Assets");
        CHECK(GDEAssetsLocator::FindApplicationAssetsPreferring(lonely.Path(), lonely.Path() / "Missing", RetroStartup::AssetsFolderName).empty());
    }
}
