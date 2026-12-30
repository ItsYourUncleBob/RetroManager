#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

#include "Error.h"
#include "Import/Legacy/LegacyObject.h"
#include "Import/Legacy/LegacyReport.h"
#include "JsonValue.h"

namespace RetroManager
{

// The reading that both old project files share: the file itself, the structure keys of an object and the generic object tree. No instances.
class LegacyObjectReader
{
public:
    LegacyObjectReader() = delete;

    // Reads and parses a file. An Error (with a message the user can act on) for a file that cannot be read or is not JSON.
    [[nodiscard]] static std::expected<GenericData::JsonValue, GenericData::Error> LoadFile(const std::filesystem::path& file);
    [[nodiscard]] static std::expected<GenericData::JsonValue, GenericData::Error> ParseText(std::string_view text, const std::filesystem::path& file);
    // Checks that the root is an object of class `expected`; the Error says what the file is when it is something else.
    [[nodiscard]] static std::expected<void, GenericData::Error> CheckRoot(const GenericData::JsonValue& root, std::string_view expected,
                                                                         std::string_view kindText, const std::filesystem::path& file);

    // The `$type` of an object node, "" when it has none.
    [[nodiscard]] static std::string TypeOf(const GenericData::JsonValue& node);
    // `GDEName`, else the older `objectName`.
    [[nodiscard]] static std::string NameOf(const GenericData::JsonValue& node);
    [[nodiscard]] static std::uint64_t IdOf(const GenericData::JsonValue& node);
    // The objects of `Children` (or the older `children`), in file order; an empty list when there are none.
    [[nodiscard]] static const std::vector<GenericData::JsonValue>& ChildrenOf(const GenericData::JsonValue& node);
    [[nodiscard]] static const std::vector<GenericData::JsonValue>& ComponentsOf(const GenericData::JsonValue& node);

    // Reads a node of a class that has no typed reader, and everything below it. Counts every class read; a class it does not know is counted as
    // unknown (with its children) and left out; a property it does not know is counted and left out; a property with no home is counted as not
    // carried and left out. Only carried properties are kept.
    [[nodiscard]] static LegacyObject Read(const GenericData::JsonValue& node, LegacyReport& report);
    // Counts a property of a typed reader's class that is not one of its carried properties: unknown, or known without a home (`example` names
    // the owner in the report).
    static void CountOtherProperty(std::string_view type, std::string_view key, const GenericData::JsonValue& value, std::string_view example,
                                   LegacyReport& report);
};

} // namespace RetroManager
