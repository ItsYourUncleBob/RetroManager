// The committed App/Tests/Data/SmallProject is written by TestProjectBuilder (mode Small). To regenerate it after a change to the
// data classes, set RETROMANAGER_WRITE_SMALLPROJECT=1 and run RetroManagerTests; the test then rewrites the files before checking.
#define _CRT_SECURE_NO_WARNINGS

// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>

#include "GDDescription.h"
#include "GDDocument.h"
#include "GDLoader.h"
#include "Support/TestObjectCompare.h"
#include "Support/TestProjectBuilder.h"

using namespace GenericData;
using namespace RetroManagerTests;

TEST_CASE("The committed SmallProject loads and matches the project the builder makes")
{
    const std::filesystem::path folder = std::filesystem::path(RETRO_TEST_DATA_DIR) / "SmallProject";
    TestProjectBuilder built(TestProjectMode::Small);

    if (std::getenv("RETROMANAGER_WRITE_SMALLPROJECT") != nullptr)
    {
        std::error_code ec;
        std::filesystem::remove_all(folder, ec);
        built.Save(folder, "Small");
    }

    GDDocument loaded("Loaded");
    GDLoader loader(GDDescription::Instance());
    REQUIRE(loader.LoadProject(loaded, folder).has_value());
    CHECK(loader.Problems().empty());
    const CompareReport report = TestObjectCompare::Compare(*built.Document().Root(), *loaded.Root());
    CHECK_MESSAGE(report.firstDifference.empty(), report.firstDifference);
    CHECK(report.objects > 50);
}
