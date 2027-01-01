#include "Support/TestImportProject.h"

#include <doctest/doctest.h>

#include <format>
#include <fstream>

#include "Data/Games/GamesConfig.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroSystems.h"
#include "GDDescription.h"
#include "GDLoader.h"
#include "GDRegistry.h"
#include "GDSerializer.h"
#include "Import/ImportService.h"
#include "Support/TestNewProject.h"
#include "Support/TestObjectCompare.h"

namespace RetroManagerTests
{

using namespace GenericData;
using namespace RetroManager;

namespace
{

constexpr const char* TableText = R"({"$format": "RetroManager.Systems", "$formatVersion": 1, "Systems": [
 {"Id": "snes", "CacheId": 21, "DisplayName": "Super Nintendo", "Category": "Console", "Extensions": [".sfc", ".smc", ".zip"]},
 {"Id": "nes", "CacheId": 17, "DisplayName": "Nintendo", "Category": "Console", "Extensions": [".nes", ".zip"]},
 {"Id": "ps2", "CacheId": 18, "DisplayName": "PlayStation 2", "BiosListNames": ["PS2"], "Category": "Console", "Extensions": [".chd", ".cue", ".bin", ".m3u", ".iso"]},
 {"Id": "psx", "CacheId": 19, "DisplayName": "PlayStation", "Category": "Console", "Extensions": [".chd", ".cue", ".bin"]},
 {"Id": "gba", "CacheId": 23, "DisplayName": "Game Boy Advance", "BiosListNames": ["Nintendo Gameboy Advance"], "Category": "Handheld", "Extensions": [".gba", ".zip"]},
 {"Id": "mame", "CacheId": 9, "DisplayName": "MAME", "Category": "Arcade", "Extensions": [".zip", ".chd"], "IsArcade": true, "UsesMameDeps": true},
 {"Id": "3do", "CacheId": 40, "DisplayName": "3DO", "Category": "Console", "Extensions": [".iso", ".chd", ".cue"]},
 {"Id": "daphne", "CacheId": 41, "DisplayName": "Daphne", "Category": "Arcade", "Extensions": [".daphne", ".zip"]},
 {"Id": "neogeo", "CacheId": 15, "DisplayName": "Neo Geo", "Category": "Arcade", "Extensions": [".zip"], "IsArcade": true, "UsesMameDeps": true},
 {"Id": "fbneo", "CacheId": 28, "DisplayName": "Final Burn Neo", "Category": "Arcade", "Extensions": [".zip", ".7z"], "IsArcade": true, "UsesMameDeps": true}
]})";

template <class T>
T* FindChild(const GDItem& parent)
{
    for (const auto& child : parent.Children())
    {
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    }
    return nullptr;
}

std::string Escape(const std::string& text)
{
    std::string result;
    for (const char c : text)
    {
        switch (c)
        {
        case '&': result += "&amp;"; break;
        case '<': result += "&lt;"; break;
        case '>': result += "&gt;"; break;
        default: result += c;
        }
    }
    return result;
}

} // namespace

TestImportProject::TestImportProject(const std::string& name) : m_folder(name), m_table(*RetroSystemTable::LoadText(TableText))
{
    std::filesystem::create_directories(FilesRoot());
    m_document.SetPath(m_folder.Path() / "Test.rmproj");
    REQUIRE(m_document.SetRoot(TestNewProject::Create(m_document)).has_value());
}

RetroFolderSource* TestImportProject::AddFolder(const std::string& name, const std::string& path, bool roms, bool metadata)
{
    GDItem* config = FindChild<GamesConfig>(*FindChild<GamesData>(*m_document.Root()));
    auto source = GDRegistry::Instance().Create<RetroFolderSource>(CreateMode::New);
    source->SetName(name);
    source->SetFolderPath(path);
    source->SetUseForRoms(roms);
    source->SetUseForMetaData(metadata);
    RetroFolderSource* raw = source.get();
    REQUIRE(config->AddChild(std::move(source)).has_value());
    return raw;
}

RetroImageSource* TestImportProject::AddImage(const std::string& name, const std::string& path, bool roms, bool metadata)
{
    GDItem* config = FindChild<GamesConfig>(*FindChild<GamesData>(*m_document.Root()));
    auto source = GDRegistry::Instance().Create<RetroImageSource>(CreateMode::New);
    source->SetName(name);
    source->SetFilename(path);
    source->SetUseForRoms(roms);
    source->SetUseForMetaData(metadata);
    RetroImageSource* raw = source.get();
    REQUIRE(config->AddChild(std::move(source)).has_value());
    return raw;
}

RetroSystem* TestImportProject::AddSystem(const std::string& folderName)
{
    GDItem* systems = FindChild<RetroSystems>(*FindChild<GamesData>(*m_document.Root()));
    auto system = GDRegistry::Instance().Create<RetroSystem>(CreateMode::New);
    system->SetName(folderName);
    system->SetSystem(folderName);
    system->SetIsIncluded(true);
    RetroSystem* raw = system.get();
    REQUIRE(systems->AddChild(std::move(system)).has_value());
    return raw;
}

RetroGame* TestImportProject::AddGame(RetroSystem* system, const std::string& name, const std::string& romPath, bool included)
{
    auto game = GDRegistry::Instance().Create<RetroGame>(CreateMode::New);
    game->SetName(name);
    game->SetRomPath(romPath);
    game->SetIsIncluded(included);
    RetroGame* raw = game.get();
    REQUIRE(system->AddChild(std::move(game)).has_value());
    return raw;
}

RetroSystem* TestImportProject::System(const std::string& folderName)
{
    GDItem* systems = FindChild<RetroSystems>(*FindChild<GamesData>(*m_document.Root()));
    for (const auto& child : systems->Children())
    {
        if (child->Name() == folderName)
            return dynamic_cast<RetroSystem*>(child.get());
    }
    return nullptr;
}

RetroGame* TestImportProject::Game(const std::string& system, const std::string& name)
{
    RetroSystem* sys = System(system);
    if (sys == nullptr)
        return nullptr;
    for (const auto& child : sys->Children())
    {
        if (child->Name() == name)
            return dynamic_cast<RetroGame*>(child.get());
    }
    return nullptr;
}

std::size_t TestImportProject::GameCount(const std::string& system)
{
    RetroSystem* sys = System(system);
    return sys == nullptr ? 0 : sys->Children().size();
}

std::string TestImportProject::GameListXml(const std::vector<TestListEntry>& entries)
{
    std::string xml = "<?xml version=\"1.0\"?>\n<gameList>\n";
    for (const TestListEntry& e : entries)
    {
        xml += e.gameId != 0 ? std::format("  <game id=\"{}\">\n", e.gameId) : std::string("  <game>\n");
        xml += "    <path>" + Escape(e.path) + "</path>\n";
        if (!e.name.empty())
            xml += "    <name>" + Escape(e.name) + "</name>\n";
        if (!e.desc.empty())
            xml += "    <desc>" + Escape(e.desc) + "</desc>\n";
        if (e.screenScraperId != 0)
            xml += std::format("    <id>{}</id>\n", e.screenScraperId);
        if (!e.cheevosHash.empty())
            xml += "    <cheevosHash>" + e.cheevosHash + "</cheevosHash>\n";
        if (!e.developer.empty())
            xml += "    <developer>" + Escape(e.developer) + "</developer>\n";
        if (!e.crc32.empty())
            xml += "    <crc32>" + e.crc32 + "</crc32>\n";
        if (e.favorite)
            xml += "    <favorite>true</favorite>\n";
        for (const auto& [tag, value] : e.tags)
            xml += "    <" + tag + ">" + Escape(value) + "</" + tag + ">\n";
        xml += "  </game>\n";
    }
    return xml + "</gameList>\n";
}

void TestImportProject::WriteText(const std::filesystem::path& file, const std::string& text)
{
    std::filesystem::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
}

void TestImportProject::WriteGameList(const std::filesystem::path& sourceRoot, const std::string& system, const std::vector<TestListEntry>& entries)
{
    WriteText(sourceRoot / "roms" / system / "gamelist.xml", GameListXml(entries));
}

void TestImportProject::WriteFile(const std::filesystem::path& file, const std::string& text)
{
    WriteText(file, text);
}

ImportRequest TestImportProject::Request(ImportCommandKind kind, const std::string& system)
{
    ImportRequest request;
    request.kind = kind;
    if (!system.empty())
    {
        RetroSystem* sys = System(system);
        REQUIRE(sys != nullptr);
        request.systems.push_back(sys->Id());
    }
    return request;
}

ImportResult TestImportProject::Run(ImportRequest request)
{
    const std::expected<ImportResult, Error> result = ImportService::Run(m_document, m_stack, request, m_table);
    REQUIRE_MESSAGE(result.has_value(), (result ? "" : result.error().ToString()));
    return *result;
}

void TestImportProject::Save()
{
    const std::expected<void, Error> saved = GDSerializer(GDDescription::Instance()).Save(m_document);
    REQUIRE_MESSAGE(saved.has_value(), (saved ? "" : saved.error().ToString()));
    m_stack.MarkSaved(m_document);
}

std::filesystem::path TestImportProject::SaveSnapshot(const std::string& tag)
{
    Save();
    const std::filesystem::path target = std::filesystem::path(m_folder.Path().string() + "_" + tag);
    std::error_code ec;
    std::filesystem::remove_all(target, ec);
    std::filesystem::copy(m_folder.Path(), target, std::filesystem::copy_options::recursive);
    m_snapshots.push_back(target);
    return target;
}

std::string TestImportProject::DifferenceFrom(const std::filesystem::path& snapshot, GDDocument& copy)
{
    GDLoader loader(GDDescription::Instance());
    const std::expected<void, Error> loaded = loader.LoadProject(copy, snapshot);
    if (!loaded)
        return "load failed: " + loaded.error().ToString();
    return TestObjectCompare::Compare(*copy.Root(), *m_document.Root()).firstDifference;
}

TestImportProject::~TestImportProject()
{
    std::error_code ec;
    for (const std::filesystem::path& snapshot : m_snapshots)
        std::filesystem::remove_all(snapshot, ec);
}

} // namespace RetroManagerTests
