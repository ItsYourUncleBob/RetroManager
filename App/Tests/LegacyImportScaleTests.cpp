// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <filesystem>

#include "Data/Games/GamesData.h"
#include "Data/Games/RetroSystems.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperData.h"
#include "Import/Legacy/LegacyImportRunner.h"
#include "Import/Legacy/LegacyTree.h"
#include "Support/TestFolder.h"
#include "Support/TestLegacyImport.h"
#include "Support/TestLegacyLarge.h"

using namespace GenericData;
using namespace RetroManager;
using RetroManagerTests::TestFolder;
using RetroManagerTests::TestLegacyImport;
using RetroManagerTests::TestLegacyLarge;

namespace
{

using Clock = std::chrono::steady_clock;

double Seconds(Clock::time_point from)
{
    return std::chrono::duration<double>(Clock::now() - from).count();
}

} // namespace

TEST_CASE("Legacy import: many games and scraper games are all matched")
{
    TestFolder folder("RetroManagerTests_LegacyScale");
    const LegacyImportRequest request = TestLegacyLarge::Write(folder.Path(), TestLegacyImport::Table(), 3, 1500);
    LegacyImportRunner runner(request, TestLegacyImport::Table());
    REQUIRE(runner.RunAll() == LegacyImportRunner::State::Done);
    const LegacyReport& report = runner.Report();
    CHECK(report.Counts("BatoceraGame").converted == 4500);
    CHECK(report.Counts("RetroScraperGame").converted == 4500);
    CHECK(report.Counts("RetroScraperGameMedia").converted == 13500);
    CHECK(report.Counts("RetroScraperGame").skipped == 0);
}

// The measurement of the task: 50,000 games in 30 systems with a scraper game and three media records for each. Run it in Release with
// RETRO_PERF=1 (it writes about 100 MB of made-up files to the temp folder and takes a minute or so in Debug).
TEST_CASE("Legacy import: measurement of 50,000 games in 30 systems [perf]")
{
    char* value = nullptr;
    std::size_t length = 0;
    const bool enabled = _dupenv_s(&value, &length, "RETRO_PERF") == 0 && value != nullptr;
    std::free(value);
    if (!enabled)
        return;
    TestFolder folder("RetroManagerTests_LegacyPerf");
    const auto writeStart = Clock::now();
    const LegacyImportRequest request = TestLegacyLarge::Write(folder.Path(), TestLegacyImport::Table(), 30, 1667);
    const double writeSeconds = Seconds(writeStart);
    const double gameMegabytes = static_cast<double>(std::filesystem::file_size(request.batoceraFile)) / 1048576.0;
    const double scraperMegabytes = static_cast<double>(std::filesystem::file_size(request.scraperFile)) / 1048576.0;

    LegacyImportRunner runner(request, TestLegacyImport::Table());
    const auto start = Clock::now();
    double beforeSave = 0.0;
    double save = 0.0;
    while (runner.GetState() == LegacyImportRunner::State::Running)
    {
        const bool saving = runner.Label() == "Saving the project" || runner.Label() == "Finishing";
        const auto stepStart = Clock::now();
        runner.Step();
        (saving ? save : beforeSave) += Seconds(stepStart);
    }
    const double total = Seconds(start);
    REQUIRE(runner.GetState() == LegacyImportRunner::State::Done);
    CHECK(runner.Report().Counts("BatoceraGame").converted == 30 * 1667);
    CHECK(runner.Report().Counts("RetroScraperGame").converted == 30 * 1667);
    std::printf("LegacyImport perf: %.1f MB games file, %.1f MB scraper file (written in %.1f s)\n", gameMegabytes, scraperMegabytes, writeSeconds);
    std::printf("LegacyImport perf: total %.2f s (read and convert %.2f s, save and rename %.2f s)\n", total, beforeSave, save);
}
