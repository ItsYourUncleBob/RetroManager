// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <fstream>

#include "Export/ExportManifest.h"
#include "Export/ExportPathRules.h"
#include "Support/TestFolder.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

ExportManifestFile SourceFile(const std::string& path, ExportFileRole role = ExportFileRole::Rom)
{
    ExportManifestFile file;
    file.path = path;
    file.size = 1234;
    file.time = 1700000000;
    file.role = role;
    file.origin.sourceName = "Example Source";
    file.origin.sourceId = "abc";
    file.origin.sharePath = "/roms/snes/Example Quest.sfc";
    file.origin.size = 1234;
    file.origin.time = 1699999999;
    return file;
}

std::string Manifest(const std::string& files, int version = 1)
{
    return R"({"$format":"RetroManager.ExportManifest","$formatVersion":)" + std::to_string(version) + R"(,"application":"RetroManager","files":[)" + files + "]}";
}

} // namespace

TEST_CASE("clean relative paths: what may be written below a destination's root")
{
    CHECK(ExportPathRules::CleanRelative("roms/snes/a.sfc") == "roms/snes/a.sfc");
    CHECK(ExportPathRules::CleanRelative("./a//b/./c.sfc") == "a/b/c.sfc");
    CHECK(ExportPathRules::CleanRelative("a\\b.sfc", true) == "a/b.sfc");
    CHECK(!ExportPathRules::CleanRelative("a\\b.sfc").has_value());
    CHECK(!ExportPathRules::CleanRelative("").has_value());
    CHECK(!ExportPathRules::CleanRelative(".").has_value());
    CHECK(!ExportPathRules::CleanRelative("../a").has_value());
    CHECK(!ExportPathRules::CleanRelative("a/../../b").has_value());
    CHECK(!ExportPathRules::CleanRelative("a/..").has_value());
    CHECK(!ExportPathRules::CleanRelative("/etc/passwd").has_value());
    CHECK(!ExportPathRules::CleanRelative("\\share\\x", true).has_value());
    CHECK(!ExportPathRules::CleanRelative("C:/x").has_value());
    CHECK(!ExportPathRules::CleanRelative("C:x").has_value());
    CHECK(!ExportPathRules::CleanRelative("a/b:c").has_value());
    CHECK(!ExportPathRules::CleanRelative("a/b*c").has_value());
    CHECK(!ExportPathRules::CleanRelative(".retromanager/Manifest.json").has_value());
    CHECK(ExportPathRules::CleanRelative("roms/.retromanager").has_value());
    CHECK(ExportPathRules::Parent("roms/snes/a.sfc") == "roms/snes");
    CHECK(ExportPathRules::Parent("a.sfc").empty());
    CHECK(ExportPathRules::RelativeTo("roms/snes/a/b", "roms/snes") == "a/b");
    CHECK(!ExportPathRules::RelativeTo("roms/snes2/a", "roms/snes").has_value());
}

TEST_CASE("a manifest that does not exist is an empty one")
{
    TestFolder folder("ExportManifestMissing");
    const std::expected<ExportManifest, GenericData::Error> manifest = ExportManifest::Load(folder.Path());
    REQUIRE(manifest.has_value());
    CHECK(manifest->Empty());
}

TEST_CASE("a manifest is saved atomically and reads back the same")
{
    TestFolder folder("ExportManifestRoundTrip");
    ExportManifest manifest;
    manifest.Set(SourceFile("roms/snes/Example Quest.sfc"));
    ExportManifestFile generated;
    generated.path = "roms/snes/gamelist.xml";
    generated.size = 99;
    generated.time = 1700000100;
    generated.role = ExportFileRole::GameList;
    generated.origin.generated = true;
    manifest.Set(generated);
    manifest.MarkPending({"roms/snes/Next.sfc"});
    REQUIRE(manifest.Save(folder.Path()).has_value());

    CHECK(std::filesystem::exists(ExportManifest::FileFor(folder.Path())));
    CHECK(!std::filesystem::exists(ExportManifest::FileFor(folder.Path()).string() + ".tmp"));
    const std::expected<ExportManifest, GenericData::Error> loaded = ExportManifest::Load(folder.Path());
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->Count() == 2);
    const ExportManifestFile* rom = loaded->Find("roms/snes/Example Quest.sfc");
    REQUIRE(rom != nullptr);
    CHECK(rom->size == 1234);
    CHECK(rom->time == 1700000000);
    CHECK(rom->role == ExportFileRole::Rom);
    CHECK(rom->origin.sourceName == "Example Source");
    CHECK(rom->origin.sharePath == "/roms/snes/Example Quest.sfc");
    CHECK(rom->origin.time == 1699999999);
    CHECK(!rom->origin.generated);
    CHECK(loaded->Find("roms/snes/gamelist.xml")->origin.generated);
    CHECK(loaded->IsPending("roms/snes/Next.sfc"));
    CHECK(loaded->ToText() == manifest.ToText());
}

TEST_CASE("a manifest that cannot be read is an error, never guessed")
{
    TestFolder folder("ExportManifestBad");
    const std::filesystem::path file = ExportManifest::FileFor(folder.Path());
    std::filesystem::create_directories(file.parent_path());
    {
        std::ofstream out(file, std::ios::binary);
        out << "{ this is not json";
    }
    CHECK(!ExportManifest::Load(folder.Path()).has_value());
    CHECK(!ExportManifest::FromText("[]").has_value());
    CHECK(!ExportManifest::FromText(R"({"$format":"Other","$formatVersion":1,"files":[]})").has_value());
    CHECK(!ExportManifest::FromText(R"({"$format":"RetroManager.ExportManifest","files":[]})").has_value());
    CHECK(!ExportManifest::FromText(R"({"$format":"RetroManager.ExportManifest","$formatVersion":1})").has_value());
    CHECK(!ExportManifest::FromText(Manifest(R"({"path":"a.sfc","size":-1,"time":0,"role":"rom","generated":true})")).has_value());
    CHECK(!ExportManifest::FromText(Manifest(R"({"path":"a.sfc","size":1,"time":0,"role":"nope","generated":true})")).has_value());
    CHECK(ExportManifest::FromText(Manifest(R"({"path":"a.sfc","size":1,"time":0,"role":"rom","generated":true})")).has_value());
}

TEST_CASE("a manifest of a newer version stops the export")
{
    const std::expected<ExportManifest, GenericData::Error> manifest = ExportManifest::FromText(Manifest("", 2));
    REQUIRE(!manifest.has_value());
    CHECK(manifest.error().ToString().find("newer version") != std::string::npos);
    CHECK(ExportManifest::FromText(Manifest("", 1)).has_value());
}

TEST_CASE("paths in a manifest that could reach outside the destination are rejected when it is read")
{
    const char* const bad[] = {"../outside.txt", "roms/../../outside.txt", "/etc/passwd", "C:/Windows/x", "C:x", "roms\\snes\\a.sfc", "./roms/a.sfc", "roms//a.sfc",
                               ".retromanager/Manifest.json", ""};
    for (const char* path : bad)
    {
        // Backslashes must be escaped in JSON.
        std::string escaped;
        for (const char c : std::string(path))
            escaped += c == '\\' ? std::string("\\\\") : std::string(1, c);
        const std::string text = Manifest(std::string(R"({"path":")") + escaped + R"(","size":1,"time":0,"role":"rom","generated":true})");
        INFO("path: " << path);
        CHECK(!ExportManifest::FromText(text).has_value());
    }
    // The pending list is checked the same way.
    CHECK(!ExportManifest::FromText(R"({"$format":"RetroManager.ExportManifest","$formatVersion":1,"files":[],"pending":["../x"]})").has_value());
}

TEST_CASE("a manifest records the system and game of a file, and one written before they were recorded still loads")
{
    ExportManifest manifest;
    ExportManifestFile rom = SourceFile("roms/snes/Example Quest.sfc");
    rom.system = "snes";
    rom.game = "Example Quest";
    manifest.Set(rom);
    manifest.Set(SourceFile("roms/snes/readme.txt", ExportFileRole::Text));
    const std::string text = manifest.ToText();
    // the fields are written only when they are known
    CHECK(text.find("\"system\"") != std::string::npos);
    CHECK(text.find("\"game\"") != std::string::npos);
    CHECK(text.find("\"game\"") == text.rfind("\"game\""));
    CHECK(text.find("\"system\"") == text.rfind("\"system\""));

    const std::expected<ExportManifest, GenericData::Error> loaded = ExportManifest::FromText(text);
    REQUIRE(loaded.has_value());
    CHECK(loaded->Find("roms/snes/Example Quest.sfc")->system == "snes");
    CHECK(loaded->Find("roms/snes/Example Quest.sfc")->game == "Example Quest");
    CHECK(loaded->Find("roms/snes/readme.txt")->game.empty());
    CHECK(loaded->ToText() == text);

    // the shape of a manifest of the first stage 5 build: no "system" or "game"
    const std::string old = Manifest(
        R"({"path":"roms/snes/Old Game.sfc","size":10,"time":1700000000,"role":"rom","source":"Example Source","sourceId":"abc","share":"/roms/snes/Old Game.sfc","sourceSize":10,"sourceTime":1700000000})");
    const std::expected<ExportManifest, GenericData::Error> before = ExportManifest::FromText(old);
    REQUIRE(before.has_value());
    REQUIRE(before->Count() == 1);
    CHECK(before->Find("roms/snes/Old Game.sfc")->system.empty());
    CHECK(before->Find("roms/snes/Old Game.sfc")->game.empty());
    CHECK(before->Find("roms/snes/Old Game.sfc")->origin.sourceName == "Example Source");
    CHECK(ExportPathRules::SystemOf("roms/snes/Old Game.sfc") == "snes");
    CHECK(ExportPathRules::SystemOf("bios/example.bin").empty());
    CHECK(ExportPathRules::SystemOf("roms/readme.txt").empty());
}
