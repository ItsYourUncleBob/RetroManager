#pragma once

#include <expected>
#include <string_view>

#include "Error.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// The system table as it was when the program was built (App/Assets/Data/Systems.json, the one source of the data), for a program
// that runs without the asset files. The application reads the file (RetroSystemTableService).
class EmbeddedSystemTable
{
public:
    EmbeddedSystemTable() = delete;

    [[nodiscard]] static std::string_view Text();
    [[nodiscard]] static std::expected<RetroSystemTable, GenericData::Error> Load();
};

} // namespace RetroManager
