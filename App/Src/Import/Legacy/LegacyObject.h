#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "JsonValue.h"

namespace RetroManager
{

// One object of an old project file that is not read into a typed structure: its class, name and id, its properties as the JSON values the old
// writer stored, its children and components in file order. Only the properties that are neither housekeeping nor structure are kept.
struct LegacyObject
{
    std::string type;
    // `GDEName` (older files: `objectName`).
    std::string name;
    // `UniqueId`; 0 when the file has none.
    std::uint64_t id = 0;
    std::vector<GenericData::JsonValue::Member> properties;
    std::vector<LegacyObject> children;
    std::vector<LegacyObject> components;

    // The property with this name, or null.
    [[nodiscard]] const GenericData::JsonValue* Find(std::string_view key) const;
};

} // namespace RetroManager
