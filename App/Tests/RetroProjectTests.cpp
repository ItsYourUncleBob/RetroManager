// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>

#include "GDClassRegistry.h"
#include "GDDescription.h"
#include "GDDocument.h"
#include "GDLoader.h"
#include "GDRegistry.h"
#include "GDSerializer.h"
#include "Data/RetroProject.h"
#include "Support/TestNewProject.h"

using namespace GenericData;
using namespace RetroManager;

namespace
{

namespace fs = std::filesystem;

// A fresh folder in the system temp folder, removed again at the end of the test.
class ScratchFolder
{
public:
    ScratchFolder() : m_path(fs::temp_directory_path() / "RetroManagerTests_RetroProject")
    {
        Remove();
        fs::create_directories(m_path);
    }
    ~ScratchFolder() { Remove(); }
    ScratchFolder(const ScratchFolder&) = delete;
    ScratchFolder& operator=(const ScratchFolder&) = delete;
    const fs::path& Path() const { return m_path; }

private:
    void Remove() const
    {
        std::error_code ec;
        fs::remove_all(m_path, ec);
    }

    fs::path m_path;
};

} // namespace

TEST_CASE("RetroProject is registered with the application")
{
    const GDDescription& description = GDDescription::Instance();
    CHECK(description.FindClass("RetroProject") != nullptr);
}

TEST_CASE("RetroProject is saved and loaded with its two properties")
{
    const ScratchFolder scratch;
    const fs::path file = scratch.Path() / "Test.gddata.json";

    {
        GDDocument built("Test");
        std::unique_ptr<RetroProject> project = RetroManagerTests::TestNewProject::Create(built);
        REQUIRE(project != nullptr);
        project->SetId(UniqueId(0x0001000000000001));
        project->SetName("Test");
        REQUIRE(project->SetProperty("ProjectName", Value::From(std::string("My Collection"))).has_value());
        REQUIRE(project->SetProperty("ScrapeCacheRoot", Value::From(std::string("Cache/Scrape"))).has_value());
        REQUIRE(built.SetRoot(std::move(project)).has_value());
        built.SetPath(file);
        REQUIRE(GDSerializer(GDDescription::Instance()).Save(built).has_value());
    }

    GDDocument loaded("Test");
    GDLoader loader(GDDescription::Instance());
    REQUIRE(loader.LoadProject(loaded, file).has_value());
    const auto* root = dynamic_cast<const RetroProject*>(loaded.Root());
    REQUIRE(root != nullptr);
    CHECK(root->GetProperty("ProjectName")->As<std::string>() == "My Collection");
    CHECK(root->GetProperty("ScrapeCacheRoot")->As<std::string>() == "Cache/Scrape");
}
