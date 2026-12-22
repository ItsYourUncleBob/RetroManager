#pragma once

#include <expected>
#include <filesystem>

#include "Error.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// The system table the running application uses: loaded once at start-up (before the launcher runs) and read by the system pickers
// and the Add Systems command. UI-free. Until a table is loaded (or when loading failed) it is empty, and the pickers show plain
// ids. Main thread only. No instances.
class RetroSystemTableService
{
public:
    RetroSystemTableService() = delete;

    // The file name inside the application's data folder.
    static constexpr const char* FileName = "Systems.json";

    // Loads <assetsDataDir>/Systems.json (assetsDataDir is the "Data" folder of the application asset folder). On failure the held
    // table is emptied and the Error returned; the caller logs it and starts anyway.
    static std::expected<void, GenericData::Error> Load(const std::filesystem::path& assetsDataDir);

    // The held table (empty when none was loaded).
    static const RetroSystemTable& Table() { return s_table; }
    // True when a table was loaded successfully and holds at least one system.
    static bool HasTable() { return !s_table.Systems().empty(); }

    // Replaces the held table (tests).
    static void Set(RetroSystemTable table) { s_table = std::move(table); }
    // Empties the held table.
    static void Clear() { s_table = RetroSystemTable(); }

private:
    static inline RetroSystemTable s_table;
};

} // namespace RetroManager
