// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>
#include <string_view>

#include "Systems/RetroSystemTable.h"

using namespace RetroManager;

namespace
{

// One pinned entry of the table.
struct PinnedSystem
{
    int cacheId;
    const char* id;
    int screenScraperId;
};

// The first 39 systems. THESE INTEGERS ARE STORED IN AN EXISTING ON-DISK SCRAPE CACHE (CacheId is the old platform enum value) AND MUST NEVER
// CHANGE. New systems get new CacheIds after the last one; an id or number is never reused or renumbered.
constexpr PinnedSystem Pinned[] = {
    {1, "3ds", 17},         {2, "atari2600", 26},     {3, "atari5200", 40},   {4, "atari7800", 41},   {5, "c64", 66},
    {6, "daphne", 49},      {7, "dreamcast", 23},     {8, "jaguar", 27},      {9, "mame", 75},        {10, "megadrive", 1},
    {11, "model2", 54},     {12, "model3", 55},       {13, "naomi", 56},      {14, "naomi2", 230},    {15, "neogeo", 142},
    {16, "neogeocd", 70},   {17, "nes", 3},           {18, "ps2", 58},        {19, "psx", 57},        {20, "saturn", 22},
    {21, "snes", 4},        {22, "switch", 225},      {23, "gba", 12},        {24, "3do", 29},        {25, "amiga1200", 64},
    {26, "atarist", 42},    {27, "colecovision", 48}, {28, "fbneo", 75},      {29, "gamecube", 13},   {30, "intellivision", 115},
    {31, "n64", 14},        {32, "scummvm", 123},     {33, "amiga500", 64},   {34, "amigacd32", 130}, {35, "apple2", 86},
    {36, "apple2gs", 217},  {37, "atari800", 43},     {38, "c128", 66},       {39, "mastersystem", 2},
};

// A table text with one entry, the entry's members given by the caller.
std::string One(const std::string& members)
{
    return R"({"$format": "RetroManager.Systems", "$formatVersion": 1, "Systems": [{)" + members + "}]}";
}

const std::string Good = R"("Id": "snes", "CacheId": 21, "DisplayName": "Super Nintendo", "Category": "Console", "Extensions": [".sfc", ".smc"])";

// The error text of a table text that must not load.
std::string ErrorOf(const std::string& text)
{
    const auto table = RetroSystemTable::LoadText(text);
    REQUIRE_FALSE(table.has_value());
    return std::string(table.error().Message());
}

} // namespace

TEST_CASE("The shipped system table loads")
{
    const auto table = RetroSystemTable::Load(std::filesystem::path(RETRO_ASSETS_DIR) / "Data" / "Systems.json");
    REQUIRE_MESSAGE(table.has_value(), (table ? "" : table.error().ToString()));
    CHECK(table->Systems().size() >= std::size(Pinned));
}

TEST_CASE("The first 39 systems are pinned")
{
    const auto table = RetroSystemTable::Load(std::filesystem::path(RETRO_ASSETS_DIR) / "Data" / "Systems.json");
    REQUIRE(table.has_value());
    REQUIRE(table->Systems().size() >= std::size(Pinned));
    for (std::size_t i = 0; i < std::size(Pinned); ++i)
    {
        const RetroSystemInfo& system = table->Systems()[i];
        CAPTURE(Pinned[i].id);
        CHECK(system.cacheId == Pinned[i].cacheId);
        CHECK(system.id == Pinned[i].id);
        CHECK(system.screenScraperId == Pinned[i].screenScraperId);
    }
}

TEST_CASE("Every shipped system has the fields later steps rely on")
{
    const auto table = RetroSystemTable::Load(std::filesystem::path(RETRO_ASSETS_DIR) / "Data" / "Systems.json");
    REQUIRE(table.has_value());
    for (const RetroSystemInfo& system : table->Systems())
    {
        CAPTURE(system.id);
        CHECK_FALSE(system.displayName.empty());
        CHECK_FALSE(system.extensions.empty());
    }
}

TEST_CASE("A system is read with all its fields")
{
    const auto table = RetroSystemTable::LoadText(One(
        R"("Id": "snes", "CacheId": 21, "DisplayName": "Super Nintendo", "Manufacturer": "Example", "Category": "Handheld", "ScreenScraperId": 4,
            "LaunchBoxNames": ["A", "B"], "BiosListNames": ["Super Nintendo Example"], "PixelcadeId": "pc", "Extensions": [".sfc", ".smc"], "IsArcade": true, "UsesMameDeps": true,
            "SomethingNew": {"later": 1})"));
    REQUIRE(table.has_value());
    REQUIRE(table->Systems().size() == 1);
    const RetroSystemInfo& system = table->Systems()[0];
    CHECK(system.id == "snes");
    CHECK(system.cacheId == 21);
    CHECK(system.displayName == "Super Nintendo");
    CHECK(system.manufacturer == "Example");
    CHECK(system.category == RetroSystemCategory::Handheld);
    CHECK(system.screenScraperId == 4);
    CHECK(system.launchBoxNames == std::vector<std::string>{"A", "B"});
    CHECK(system.biosListNames == std::vector<std::string>{"Super Nintendo Example"});
    CHECK(system.pixelcadeId == "pc");
    CHECK(system.extensions == std::vector<std::string>{".sfc", ".smc"});
    CHECK(system.isArcade);
    CHECK(system.usesMameDeps);
}

TEST_CASE("A BIOS list heading finds a system by its names, then its display name or id")
{
    const auto table = RetroSystemTable::LoadText(
        R"({"$format": "RetroManager.Systems", "$formatVersion": 1, "Systems": [
            {"Id": "nes", "CacheId": 17, "DisplayName": "Example Console", "BiosListNames": ["Example Famicom", " Famicom Two "], "Category": "Console"},
            {"Id": "snes", "CacheId": 21, "DisplayName": "Super Example", "Category": "Console"}]})");
    REQUIRE(table.has_value());
    REQUIRE(table->FindByBiosListHeading("example famicom") != nullptr);
    CHECK(table->FindByBiosListHeading("  EXAMPLE FAMICOM ")->id == "nes");
    CHECK(table->FindByBiosListHeading("famicom two")->id == "nes");
    CHECK(table->FindByBiosListHeading("super example")->id == "snes");
    CHECK(table->FindByBiosListHeading("SNES")->id == "snes");
    CHECK(table->FindByBiosListHeading("Nothing Like It") == nullptr);
    CHECK(table->FindByBiosListHeading("  ") == nullptr);
}

TEST_CASE("The shipped table has BIOS list names for the systems Batocera labels differently")
{
    const auto table = RetroSystemTable::Load(std::filesystem::path(RETRO_ASSETS_DIR) / "Data" / "Systems.json");
    REQUIRE(table.has_value());
    REQUIRE(table->FindByBiosListHeading("Nintendo Gameboy Advance") != nullptr);
    CHECK(table->FindByBiosListHeading("nintendo gameboy advance")->id == "gba");
    CHECK(table->FindByBiosListHeading("Apple 2 GS")->id == "apple2gs");
    CHECK(table->FindByBiosListHeading("Sega CD")->id == "megacd");
}

TEST_CASE("Lookups by id and by cache id, and the display name")
{
    const auto table = RetroSystemTable::LoadText(
        R"({"$format": "RetroManager.Systems", "$formatVersion": 1, "Systems": [
            {"Id": "nes", "CacheId": 17, "DisplayName": "Nintendo Entertainment System", "Category": "Console"},
            {"Id": "snes", "CacheId": 21, "DisplayName": "", "Category": "Console"}]})");
    REQUIRE(table.has_value());
    REQUIRE(table->Find("nes") != nullptr);
    CHECK(table->Find("nes")->cacheId == 17);
    CHECK(table->Find("missing") == nullptr);
    REQUIRE(table->FindByCacheId(21) != nullptr);
    CHECK(table->FindByCacheId(21)->id == "snes");
    CHECK(table->FindByCacheId(99) == nullptr);
    CHECK(table->Systems()[0].id == "nes");
    CHECK(table->Systems()[1].id == "snes");
    CHECK(table->DisplayName("nes") == "Nintendo Entertainment System");
    CHECK(table->DisplayName("snes") == "snes"); // no display name: the id
    CHECK(table->DisplayName("unknownsystem") == "unknownsystem");
}

TEST_CASE("Category names")
{
    for (const RetroSystemCategory category : {RetroSystemCategory::Console, RetroSystemCategory::Handheld, RetroSystemCategory::Computer,
                                               RetroSystemCategory::Arcade, RetroSystemCategory::Engine})
    {
        const auto table = RetroSystemTable::LoadText(
            One(R"("Id": "x", "CacheId": 1, "Category": ")" + std::string(RetroSystemTable::CategoryName(category)) + "\""));
        REQUIRE(table.has_value());
        CHECK(table->Systems()[0].category == category);
    }
}

TEST_CASE("A table with the wrong format or version is refused")
{
    CHECK(ErrorOf(R"({"$format": "Other", "$formatVersion": 1, "Systems": []})").find("$format") != std::string::npos);
    CHECK(ErrorOf(R"({"$formatVersion": 1, "Systems": []})").find("$format") != std::string::npos);
    CHECK(ErrorOf(R"({"$format": "RetroManager.Systems", "$formatVersion": 2, "Systems": []})").find("$formatVersion") != std::string::npos);
    CHECK(ErrorOf(R"({"$format": "RetroManager.Systems", "Systems": []})").find("$formatVersion") != std::string::npos);
    CHECK(ErrorOf(R"({"$format": "RetroManager.Systems", "$formatVersion": 1})").find("Systems") != std::string::npos);
    CHECK_FALSE(RetroSystemTable::LoadText("not json").has_value());
    CHECK_FALSE(RetroSystemTable::Load("this-file-does-not-exist.json").has_value());
}

TEST_CASE("An entry without an Id is refused")
{
    CHECK(ErrorOf(One(R"("CacheId": 1, "Category": "Console")")).find("no Id") != std::string::npos);
    CHECK(ErrorOf(One(R"("Id": "", "CacheId": 1, "Category": "Console")")).find("no Id") != std::string::npos);
}

TEST_CASE("An Id outside lowercase letters, digits, underscore and hyphen is refused")
{
    for (const char* bad : {"SNES", "super nes", "snes.1", "sn\\u00e9s"})
    {
        const std::string message = ErrorOf(One(std::string(R"("Id": ")") + bad + R"(", "CacheId": 1, "Category": "Console")"));
        CHECK_MESSAGE(message.find("Id") != std::string::npos, bad);
    }
    CHECK(RetroSystemTable::LoadText(One(R"("Id": "a_b-9", "CacheId": 1, "Category": "Console")")).has_value());
}

TEST_CASE("A duplicate Id is refused and named")
{
    const std::string message = ErrorOf(
        R"({"$format": "RetroManager.Systems", "$formatVersion": 1, "Systems": [
            {"Id": "nes", "CacheId": 1, "Category": "Console"}, {"Id": "nes", "CacheId": 2, "Category": "Console"}]})");
    CHECK(message.find("'nes'") != std::string::npos);
    CHECK(message.find("twice") != std::string::npos);
}

TEST_CASE("A missing, too small or duplicate CacheId is refused and named")
{
    CHECK(ErrorOf(One(R"("Id": "nes", "Category": "Console")")).find("'nes'") != std::string::npos);
    CHECK(ErrorOf(One(R"("Id": "nes", "Category": "Console")")).find("CacheId") != std::string::npos);
    for (const char* bad : {"0", "-3"})
    {
        const std::string message = ErrorOf(One(std::string(R"("Id": "nes", "Category": "Console", "CacheId": )") + bad));
        CHECK(message.find("'nes'") != std::string::npos);
        CHECK(message.find("CacheId") != std::string::npos);
    }
    CHECK(ErrorOf(One(R"("Id": "nes", "Category": "Console", "CacheId": "one")")).find("CacheId") != std::string::npos);
    const std::string duplicate = ErrorOf(
        R"({"$format": "RetroManager.Systems", "$formatVersion": 1, "Systems": [
            {"Id": "nes", "CacheId": 5, "Category": "Console"}, {"Id": "snes", "CacheId": 5, "Category": "Console"}]})");
    CHECK(duplicate.find("'snes'") != std::string::npos);
    CHECK(duplicate.find("'nes'") != std::string::npos);
    CHECK(duplicate.find("CacheId 5") != std::string::npos);
}

TEST_CASE("An unknown Category is refused and named")
{
    for (const char* bad : {"Spaceship", "console", ""})
    {
        const std::string message = ErrorOf(One(std::string(R"("Id": "nes", "CacheId": 1, "Category": ")") + bad + "\""));
        CHECK(message.find("'nes'") != std::string::npos);
        CHECK(message.find("Category") != std::string::npos);
    }
    CHECK(ErrorOf(One(R"("Id": "nes", "CacheId": 1)")).find("Category") != std::string::npos);
}

TEST_CASE("An extension must start with a dot and be lowercase")
{
    for (const char* bad : {"sfc", ".SFC", ".Sfc", "."})
    {
        const std::string message = ErrorOf(One(std::string(R"("Id": "snes", "CacheId": 1, "Category": "Console", "Extensions": [".ok", ")") + bad + "\"]"));
        CHECK_MESSAGE(message.find("'snes'") != std::string::npos, bad);
        CHECK_MESSAGE(message.find("extension") != std::string::npos, bad);
    }
}

TEST_CASE("Members of the wrong type are refused and named")
{
    CHECK(ErrorOf(One(Good + R"(, "ScreenScraperId": "four")")).find("ScreenScraperId") != std::string::npos);
    CHECK(ErrorOf(One(Good + R"(, "IsArcade": 1)")).find("IsArcade") != std::string::npos);
    CHECK(ErrorOf(One(Good + R"(, "LaunchBoxNames": "x")")).find("LaunchBoxNames") != std::string::npos);
    CHECK(ErrorOf(One(Good + R"(, "DisplayName": 7)")).find("DisplayName") != std::string::npos);
}

TEST_CASE("Unknown keys are ignored")
{
    const auto table = RetroSystemTable::LoadText(
        R"({"$format": "RetroManager.Systems", "$formatVersion": 1, "Extra": [1, 2], "Systems": [)" + std::string("{") + Good +
        R"(, "Future": true}]})");
    CHECK(table.has_value());
}
