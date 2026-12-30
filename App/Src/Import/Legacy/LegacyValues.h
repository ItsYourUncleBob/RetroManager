#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "JsonValue.h"
#include "Vector.h"

namespace RetroManager
{

// Reads the values of an old project file the way the old tools' loader did (QTJsonDeserialize): every function is tolerant, a missing or
// null value gives the fallback and nothing throws. No instances.
//
// The old writer stored a bool as the string "true" / "false", a 32-bit number as a JSON number, a 64-bit value as "0x%016x" (older files
// decimal), a reference as the decimal text of the target's id, a vector or point as {"x":..,"y":..}.
class LegacyValues
{
public:
    LegacyValues() = delete;

    // The text of a string; a number or bool as its text; "" for anything else and for null.
    [[nodiscard]] static std::string Text(const GenericData::JsonValue* value);
    // A JSON bool; the strings "true", "false", "1", "0", "yes", "no" (any case); a number (non-zero is true).
    [[nodiscard]] static bool Bool(const GenericData::JsonValue* value, bool fallback);
    // A JSON number or a string that holds one (a fraction is truncated); out-of-range numbers give the fallback.
    [[nodiscard]] static std::int32_t Int(const GenericData::JsonValue* value, std::int32_t fallback);
    [[nodiscard]] static double Double(const GenericData::JsonValue* value, double fallback);
    [[nodiscard]] static float Float(const GenericData::JsonValue* value, float fallback);
    // A number, "0x..." hexadecimal text, or decimal text.
    [[nodiscard]] static std::uint64_t UInt64(const GenericData::JsonValue* value, std::uint64_t fallback);
    // An id or a reference: as the old JsonToUint64 read it (hex with 0x, else decimal, else hex; the 32-digit legacy form uses its last 16 digits).
    // 0 for a missing value.
    [[nodiscard]] static std::uint64_t Id(const GenericData::JsonValue* value);
    // {"x":..,"y":..} or the text "x,y"; nothing when it is neither.
    [[nodiscard]] static std::optional<GenericData::Vector2> Point(const GenericData::JsonValue* value);
    // An array of strings (anything else in it is read with Text).
    [[nodiscard]] static std::vector<std::string> TextList(const GenericData::JsonValue* value);
    // The member with this name of an object, or null.
    [[nodiscard]] static const GenericData::JsonValue* Member(const GenericData::JsonValue& object, std::string_view key);
};

} // namespace RetroManager
