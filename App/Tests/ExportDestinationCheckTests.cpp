// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "Export/ExportDestinationCheck.h"
#include "Support/TestFolder.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

namespace
{

ImportSourceInfo FolderSource(const std::string& name, const fs::path& location)
{
    ImportSourceInfo source;
    source.name = name;
    source.location = location;
    return source;
}

} // namespace

TEST_CASE("a destination folder that exists, outside the sources and the project, is accepted")
{
    TestFolder folder("DestCheckOk");
    const fs::path project = folder.Path() / "project";
    const fs::path source = folder.Path() / "source";
    const fs::path root = folder.Path() / "device";
    fs::create_directories(project);
    fs::create_directories(source);
    fs::create_directories(root);
    const std::vector<ImportSourceInfo> sources = {FolderSource("main", source)};
    CHECK_FALSE(ExportDestinationCheck::Problem("Staging", root.generic_string(), project, sources).has_value());
    // a relative root is resolved against the project folder
    fs::create_directories(project / "out");
    CHECK_FALSE(ExportDestinationCheck::Problem("Staging", "out", project, sources).has_value());
    // an image source is a file: it does not count as a folder
    ImportSourceInfo image;
    image.name = "image";
    image.isImage = true;
    image.location = root / "device.img";
    CHECK_FALSE(ExportDestinationCheck::Problem("Staging", root.generic_string(), project, {image}).has_value());
}

TEST_CASE("a destination folder that is not set, not there, not a folder or the project folder is refused, and never created")
{
    TestFolder folder("DestCheckBad");
    const fs::path project = folder.Path() / "project";
    fs::create_directories(project);
    const fs::path file = folder.Path() / "file.txt";
    std::ofstream(file) << "x";
    const fs::path missing = folder.Path() / "missing";

    auto text = [&](const std::string& root)
    {
        const std::optional<std::string> problem = ExportDestinationCheck::Problem("Staging", root, project, {});
        REQUIRE(problem.has_value());
        return *problem;
    };
    CHECK(text("").find("has no folder set") != std::string::npos);
    CHECK(text(missing.generic_string()).find("does not exist") != std::string::npos);
    CHECK(text(missing.generic_string()).find("Staging") != std::string::npos);
    CHECK_FALSE(fs::exists(missing));
    CHECK(text(file.generic_string()).find("is not a folder") != std::string::npos);
    CHECK(text(project.generic_string()).find("project folder") != std::string::npos);
    CHECK(text((project / ".").generic_string()).find("project folder") != std::string::npos);
}

TEST_CASE("a destination folder inside a folder source, or containing one, is refused (case does not matter)")
{
    TestFolder folder("DestCheckSources");
    const fs::path project = folder.Path() / "project";
    const fs::path share = folder.Path() / "devices" / "share";
    fs::create_directories(project);
    fs::create_directories(share / "roms");
    const std::vector<ImportSourceInfo> sources = {FolderSource("Share", share)};
    for (const fs::path& root : {share, share / "roms", fs::path(share.generic_string() + "/")})
    {
        const std::optional<std::string> problem = ExportDestinationCheck::Problem("Staging", root.generic_string(), project, sources);
        REQUIRE(problem.has_value());
        CHECK(problem->find("write into a source") != std::string::npos);
        CHECK(problem->find("Share") != std::string::npos);
    }
    const std::optional<std::string> parent = ExportDestinationCheck::Problem("Staging", (folder.Path() / "devices").generic_string(), project, sources);
    REQUIRE(parent.has_value());
    CHECK(parent->find("contains the source") != std::string::npos);
#ifdef _WIN32
    std::string shouted = (share / "roms").generic_string();
    for (char& c : shouted)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    CHECK(ExportDestinationCheck::Problem("Staging", shouted, project, sources).has_value());
#endif
    // a folder next to the source with a similar name is not inside it
    fs::create_directories(folder.Path() / "devices" / "share2");
    CHECK_FALSE(ExportDestinationCheck::Problem("Staging", (folder.Path() / "devices" / "share2").generic_string(), project, sources).has_value());
    CHECK(ExportDestinationCheck::IsSameOrInside(share / "roms", share));
    CHECK_FALSE(ExportDestinationCheck::IsSameOrInside(folder.Path() / "devices" / "share2", share));
}
