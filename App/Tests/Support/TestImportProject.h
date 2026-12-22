#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "Data/Games/RetroFolderSource.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroImageSource.h"
#include "Data/Games/RetroSystem.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Import/ImportRequest.h"
#include "Import/ImportResult.h"
#include "Support/TestFolder.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManagerTests
{

// One <game> of a made-up gamelist.xml.
struct TestListEntry
{
    std::string path;
    std::string name;
    std::string desc = "A made-up description.";
    int gameId = 0;
    int screenScraperId = 0;
    std::string cheevosHash;
    std::string developer;
    std::string crc32;
    bool favorite = false;
    // Other tags: "image" -> "./media/images/Game.png".
    std::map<std::string, std::string> tags;
};

// Builds a small project (in a document of its own, with a command stack) and the made-up gamelists and ROM files it imports. Everything is
// under a temporary folder that is removed again.
class TestImportProject
{
public:
    explicit TestImportProject(const std::string& name);
    ~TestImportProject();

    GenericData::GDDocument& Document() { return m_document; }
    GenericData::GDCommandStack& Stack() { return m_stack; }
    const RetroManager::RetroSystemTable& Table() const { return m_table; }
    // The folder of the project file; sources and files made by the helpers below are in `Root() / "files"`.
    const std::filesystem::path& Root() const { return m_folder.Path(); }
    std::filesystem::path FilesRoot() const { return m_folder.Path() / "files"; }

    // Adds a source at the end of the list (the end has the lowest priority). `path` may be relative to the project folder.
    RetroManager::RetroFolderSource* AddFolder(const std::string& name, const std::string& path, bool roms, bool metadata);
    RetroManager::RetroImageSource* AddImage(const std::string& name, const std::string& path, bool roms, bool metadata);
    RetroManager::RetroSystem* AddSystem(const std::string& folderName);
    RetroManager::RetroGame* AddGame(RetroManager::RetroSystem* system, const std::string& name, const std::string& romPath, bool included = true);

    RetroManager::RetroSystem* System(const std::string& folderName);
    // The first game of the system with this name, or null.
    RetroManager::RetroGame* Game(const std::string& system, const std::string& name);
    std::size_t GameCount(const std::string& system);

    // Writes `<folder>/<layout>/<system>/gamelist.xml` ("roms" as layout part: `rootFolder / "roms" / system`), and empty ROM files.
    static std::string GameListXml(const std::vector<TestListEntry>& entries);
    static void WriteText(const std::filesystem::path& file, const std::string& text);
    static void WriteGameList(const std::filesystem::path& sourceRoot, const std::string& system, const std::vector<TestListEntry>& entries);
    static void WriteFile(const std::filesystem::path& file, const std::string& text = "made-up content");

    // Runs a command through the synchronous service on this project.
    RetroManager::ImportResult Run(RetroManager::ImportRequest request);
    RetroManager::ImportRequest Request(RetroManager::ImportCommandKind kind, const std::string& system = {});

    // Saves the project (the saved state is the baseline of IsDirty).
    void Save();
    // Saves the project and copies the saved files to a folder of their own: a state to compare later states with.
    std::filesystem::path SaveSnapshot(const std::string& tag);
    // Loads a snapshot into `copy`; returns an empty text when the live tree equals it, else what differs.
    std::string DifferenceFrom(const std::filesystem::path& snapshot, GenericData::GDDocument& copy);

private:
    TestFolder m_folder;
    std::vector<std::filesystem::path> m_snapshots;
    GenericData::GDDocument m_document{"ImportTest"};
    GenericData::GDCommandStack m_stack;
    RetroManager::RetroSystemTable m_table;
};

} // namespace RetroManagerTests
