#include "Systems/RetroSystemTableService.h"

#include <utility>

namespace RetroManager
{

std::expected<void, GenericData::Error> RetroSystemTableService::Load(const std::filesystem::path& assetsDataDir)
{
    std::expected<RetroSystemTable, GenericData::Error> loaded = RetroSystemTable::Load(assetsDataDir / FileName);
    if (!loaded)
    {
        s_table = RetroSystemTable();
        return std::unexpected(std::move(loaded.error()));
    }
    s_table = std::move(*loaded);
    return {};
}

} // namespace RetroManager
