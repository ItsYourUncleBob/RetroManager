#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "JsonValue.h"

namespace RetroManager
{

// Old enum values by name or number. The old tools wrote an enum as its name ("kBoxFront"); the new enums use the same names without the 'k' and in
// the same order, so a value is found by name in the new enum (leading 'k' removed, case ignored) and, when the file holds a number, by its
// index. No instances.
class LegacyEnums
{
public:
    LegacyEnums() = delete;

    // The value of the registered enum `enumName` (a new enum, for example "GameImageMediaType") for an old value; nothing when it has no such name or
    // number.
    [[nodiscard]] static std::optional<std::int64_t> Parse(std::string_view enumName, const GenericData::JsonValue* value);
    // Parses every item of an array; items that do not parse are left out and counted in `unknown`.
    [[nodiscard]] static std::vector<std::int64_t> ParseList(std::string_view enumName, const GenericData::JsonValue* value, std::size_t& unknown);
    // The same for a name as text.
    [[nodiscard]] static std::optional<std::int64_t> ParseName(std::string_view enumName, std::string_view name);
};

} // namespace RetroManager
