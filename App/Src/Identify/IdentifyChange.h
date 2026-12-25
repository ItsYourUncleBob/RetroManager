#pragma once

#include <string>

#include "Data/RetroEnums.h"
#include "UniqueId.h"

namespace RetroManager
{

// What identification does to one game: the values it ends with (applied where they differ) and the name change, if any.
struct IdentifyChange
{
    GenericData::UniqueId gameId;
    std::string identifiedName;
    std::string identifiedBy;
    DumpStatus status = DumpStatus::NotChecked;
    // The name replaces the file name: the item name must still be `oldName` when it is applied.
    bool rename = false;
    std::string oldName;
    std::string newName;
};

} // namespace RetroManager
