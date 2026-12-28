// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include "Scraper/Media/MediaMaintenanceText.h"

using namespace RetroManager;

TEST_CASE("Counts have thousands separators and the Verify text names what was removed and kept")
{
    CHECK(MediaMaintenanceText::Count(0) == "0");
    CHECK(MediaMaintenanceText::Count(999) == "999");
    CHECK(MediaMaintenanceText::Count(1234567) == "1,234,567");

    VerifyResult result;
    result.checked = 1200;
    result.removed = 14;
    result.keptPeeked = 3;
    result.keptInPlaceMissing = 1;
    result.systems["snes"].removed = 14;
    result.systems["snes"].checked = 900;
    CHECK(MediaMaintenanceText::VerifyStatus("Verify Media Cache", result) == "Verify Media Cache: 1,200 records checked, 14 removed, 1,186 kept");
    const std::string text = MediaMaintenanceText::Verify("Verify Media Cache", result, {});
    CHECK(text.find("removed: snes: 14 of 900") != std::string::npos);
    CHECK(text.find("kept: 3 peeked-only records") != std::string::npos);
    CHECK(text.find("skipped:") == std::string::npos);
    result.cancelled = true;
    CHECK(MediaMaintenanceText::VerifyStatus("Verify Media Cache", result) == "Verify Media Cache: cancelled; nothing was removed");
    CHECK(MediaMaintenanceText::VerifyQuestion(1).find("1 record.") != std::string::npos);
    CHECK(MediaMaintenanceText::VerifyQuestion(2500).find("2,500 records") != std::string::npos);
}

TEST_CASE("Dangling nodes are listed up to 50 and the rest is counted")
{
    VerifyResult result;
    result.checked = 10;
    std::vector<MissingNode> dangling;
    for (int i = 0; i < 53; ++i)
    {
        MissingNode node;
        node.systemId = "snes";
        node.gameName = "Game " + std::to_string(i);
        node.storageLocation = "Game/file.png";
        dangling.push_back(node);
    }
    const std::string text = MediaMaintenanceText::Verify("Verify Media Cache", result, dangling);
    CHECK(text.find("the project has 53 nodes") != std::string::npos);
    CHECK(text.find("Game 49") != std::string::npos);
    CHECK(text.find("Game 50") == std::string::npos);
    CHECK(text.find("... and 3 more") != std::string::npos);
}

TEST_CASE("The Re-evaluate status counts what changed, stayed, was pinned, skipped and locked")
{
    ReevaluateSummary summary;
    summary.looked = 12;
    summary.changed = 3;
    summary.stayed = 8;
    summary.pinned = 2;
    summary.skipped = 1;
    summary.locked = 4;
    CHECK(MediaMaintenanceText::ReevaluateStatus("Re-evaluate Best Matches", summary, false) ==
          "Re-evaluate Best Matches: 12 slots looked at: 3 changed, 8 stayed (2 pinned), 1 skipped; 4 locked slots were not touched");
    summary.looked = 1;
    summary.locked = 1;
    CHECK(MediaMaintenanceText::ReevaluateStatus("Re-evaluate Best Matches", summary, false).find("1 slot looked at") != std::string::npos);
    CHECK(MediaMaintenanceText::ReevaluateStatus("Re-evaluate Best Matches", summary, false).find("1 locked slot was not touched") != std::string::npos);
}
