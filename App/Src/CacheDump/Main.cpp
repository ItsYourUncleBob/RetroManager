// CacheDump: a console program that prints a scrape cache and checks that it reads and writes back unchanged (Docs/Design/ScrapeCache.md).
// All of the work is in CacheDumpCommand; this file brings the arguments and the console to it. It never writes into the cache.
#include <expected>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#include "Scraper/Cache/CacheDumpCommand.h"
#include "StringUtil.h"
#include "Systems/RetroSystemTable.h"

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#endif

namespace
{

// The system table is only for names: without it (a program moved away from its build) the platform integers are printed as "#n".
bool LoadTable(const std::vector<std::string>& arguments, std::optional<RetroManager::RetroSystemTable>& table)
{
    std::filesystem::path file = std::filesystem::path(RETRO_ASSETS_DIR) / "Data" / "Systems.json";
    for (std::size_t i = 0; i + 1 < arguments.size(); ++i)
        if (arguments[i] == "--systems")
            file = std::filesystem::path(GenericData::StringUtil::ToWide(arguments[i + 1]));
    std::expected<RetroManager::RetroSystemTable, GenericData::Error> loaded = RetroManager::RetroSystemTable::Load(file);
    if (!loaded)
        return false;
    table = std::move(*loaded);
    return true;
}

int Run(std::vector<std::string> arguments)
{
    std::ios::sync_with_stdio(false);
    // `--systems <Systems.json>` replaces the table of the build and is not part of the command.
    std::optional<RetroManager::RetroSystemTable> table;
    LoadTable(arguments, table);
    for (std::size_t i = 0; i + 1 < arguments.size(); ++i)
        if (arguments[i] == "--systems")
        {
            arguments.erase(arguments.begin() + static_cast<std::ptrdiff_t>(i), arguments.begin() + static_cast<std::ptrdiff_t>(i) + 2);
            break;
        }
    return RetroManager::CacheDumpCommand::Run(arguments, table ? &*table : nullptr, std::cout, std::cerr);
}

} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
{
    // Bytes go out unchanged (no CR LF translation, no code page): the output is UTF-8 whatever the console uses.
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
    SetConsoleOutputCP(CP_UTF8);
    std::vector<std::string> arguments;
    for (int i = 1; i < argc; ++i)
        arguments.push_back(GenericData::StringUtil::FromWide(argv[i]));
    return Run(std::move(arguments));
}
#else
int main(int argc, char** argv)
{
    std::vector<std::string> arguments(argv + 1, argv + argc);
    return Run(std::move(arguments));
}
#endif
