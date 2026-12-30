#include "Import/Legacy/LegacyObjectReader.h"

#include "Import/Legacy/LegacySchema.h"
#include "Import/Legacy/LegacyValues.h"
#include "JsonParser.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::JsonParser;
using GenericData::JsonValue;

namespace
{

const std::vector<JsonValue>& NoItems()
{
    static const std::vector<JsonValue> none;
    return none;
}

// True for a value that is worth a line in the report when it is not carried: not empty, not zero, not false.
bool HasContent(const JsonValue& value)
{
    switch (value.GetKind())
    {
    case JsonValue::Kind::String: return !value.AsString().empty() && value.AsString() != "0" && value.AsString() != "false";
    case JsonValue::Kind::Number: return value.ToDouble().value_or(0.0) != 0.0;
    case JsonValue::Kind::Bool: return value.AsBool();
    case JsonValue::Kind::Array: return !value.Items().empty();
    case JsonValue::Kind::Object: return !value.Members().empty();
    default: return false;
    }
}

} // namespace

std::expected<JsonValue, Error> LegacyObjectReader::LoadFile(const std::filesystem::path& file)
{
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec))
        return std::unexpected(Error("The file does not exist or is not a file", file));
    std::expected<JsonValue, Error> parsed = JsonParser::ParseFile(file);
    if (!parsed)
    {
        Error error = parsed.error();
        error.WithContext("The file is not JSON");
        return std::unexpected(std::move(error));
    }
    return parsed;
}

std::expected<JsonValue, Error> LegacyObjectReader::ParseText(std::string_view text, const std::filesystem::path& file)
{
    std::expected<JsonValue, Error> parsed = JsonParser::Parse(text, file);
    if (!parsed)
    {
        Error error = parsed.error();
        error.WithContext("The file is not JSON");
        return std::unexpected(std::move(error));
    }
    return parsed;
}

std::expected<void, Error> LegacyObjectReader::CheckRoot(const JsonValue& root, std::string_view expected, std::string_view kindText,
                                                         const std::filesystem::path& file)
{
    if (!root.IsObject())
        return std::unexpected(Error(std::string("This is not ") + std::string(kindText) + ": the file does not hold a project object", file));
    const std::string type = TypeOf(root);
    if (type == expected)
        return {};
    if (type.empty())
        return std::unexpected(Error(std::string("This is not ") + std::string(kindText) + ": the project object has no class", file));
    return std::unexpected(Error(std::string("This is not ") + std::string(kindText) + ": the file holds a " + type, file));
}

std::string LegacyObjectReader::TypeOf(const JsonValue& node)
{
    return node.IsObject() ? LegacyValues::Text(node.Find("$type")) : std::string();
}

std::string LegacyObjectReader::NameOf(const JsonValue& node)
{
    if (!node.IsObject())
        return {};
    if (const JsonValue* name = node.Find("GDEName"))
        return LegacyValues::Text(name);
    return LegacyValues::Text(node.Find("objectName"));
}

std::uint64_t LegacyObjectReader::IdOf(const JsonValue& node)
{
    if (!node.IsObject())
        return 0;
    if (const JsonValue* id = node.Find("UniqueId"))
        return LegacyValues::Id(id);
    return LegacyValues::Id(node.Find("uniqueId"));
}

const std::vector<JsonValue>& LegacyObjectReader::ChildrenOf(const JsonValue& node)
{
    if (!node.IsObject())
        return NoItems();
    const JsonValue* children = node.Find("Children");
    if (children == nullptr)
        children = node.Find("children");
    return children != nullptr && children->IsArray() ? children->Items() : NoItems();
}

const std::vector<JsonValue>& LegacyObjectReader::ComponentsOf(const JsonValue& node)
{
    const JsonValue* components = node.IsObject() ? node.Find("Components") : nullptr;
    return components != nullptr && components->IsArray() ? components->Items() : NoItems();
}

void LegacyObjectReader::CountOtherProperty(std::string_view type, std::string_view key, const JsonValue& value, std::string_view example,
                                            LegacyReport& report)
{
    if (LegacySchema::IsStructure(key))
        return;
    const LegacyPropertyInfo info = LegacySchema::Classify(type, key);
    switch (info.use)
    {
    case LegacyPropertyUse::Unknown: report.UnknownProperty(type, key); break;
    case LegacyPropertyUse::Skipped:
        if (HasContent(value))
            report.NotCarried(std::string(type) + "." + std::string(key), info.reason, example);
        break;
    default: break;
    }
}

LegacyObject LegacyObjectReader::Read(const JsonValue& node, LegacyReport& report)
{
    LegacyObject object;
    object.type = TypeOf(node);
    object.name = NameOf(node);
    object.id = IdOf(node);
    report.Read(object.type);
    for (const JsonValue::Member& member : node.Members())
    {
        if (LegacySchema::IsStructure(member.first))
            continue;
        const LegacyPropertyInfo info = LegacySchema::Classify(object.type, member.first);
        if (info.use == LegacyPropertyUse::Carried)
            object.properties.push_back(member);
        else
            CountOtherProperty(object.type, member.first, member.second, object.name, report);
    }
    for (const JsonValue& child : ChildrenOf(node))
    {
        const std::string childType = TypeOf(child);
        if (childType.empty() || !LegacySchema::IsKnownClass(childType))
        {
            report.UnknownClass(childType.empty() ? "(no class)" : childType);
            continue;
        }
        object.children.push_back(Read(child, report));
    }
    for (const JsonValue& component : ComponentsOf(node))
    {
        const std::string componentType = TypeOf(component);
        if (componentType.empty() || !LegacySchema::IsKnownClass(componentType))
        {
            report.UnknownClass(componentType.empty() ? "(no class)" : componentType);
            continue;
        }
        object.components.push_back(Read(component, report));
    }
    return object;
}

} // namespace RetroManager
