#include "Systems/RetroSystemTable.h"

#include <cstdint>
#include <format>
#include <utility>

#include "FileUtil.h"
#include "JsonParser.h"
#include "JsonValue.h"
#include "Systems/BiosHeadingMatch.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::JsonValue;

namespace
{

constexpr std::string_view FormatName = "RetroManager.Systems";
constexpr std::int64_t FormatVersion = 1;

bool IsIdChar(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

bool IsValidId(std::string_view id)
{
    if (id.empty())
        return false;
    for (const char c : id)
    {
        if (!IsIdChar(c))
            return false;
    }
    return true;
}

bool IsValidExtension(std::string_view extension)
{
    if (extension.size() < 2 || extension[0] != '.')
        return false;
    for (const char c : extension)
    {
        if (c >= 'A' && c <= 'Z')
            return false;
    }
    return true;
}

// Reads the optional text member `key` (absent: left alone).
std::expected<void, Error> ReadText(const JsonValue& entry, const char* key, std::string_view label, std::string& out)
{
    const JsonValue* value = entry.Find(key);
    if (value == nullptr)
        return {};
    if (!value->IsString())
        return std::unexpected(Error(std::format("{}: {} must be text", label, key)));
    out = std::string(value->AsString());
    return {};
}

std::expected<void, Error> ReadInt(const JsonValue& entry, const char* key, std::string_view label, int& out)
{
    const JsonValue* value = entry.Find(key);
    if (value == nullptr)
        return {};
    const std::optional<std::int64_t> number = value->IsNumber() ? value->ToInt64() : std::nullopt;
    if (!number)
        return std::unexpected(Error(std::format("{}: {} must be an integer", label, key)));
    out = static_cast<int>(*number);
    return {};
}

std::expected<void, Error> ReadBool(const JsonValue& entry, const char* key, std::string_view label, bool& out)
{
    const JsonValue* value = entry.Find(key);
    if (value == nullptr)
        return {};
    if (!value->IsBool())
        return std::unexpected(Error(std::format("{}: {} must be true or false", label, key)));
    out = value->AsBool();
    return {};
}

std::expected<void, Error> ReadTextList(const JsonValue& entry, const char* key, std::string_view label, std::vector<std::string>& out)
{
    const JsonValue* value = entry.Find(key);
    if (value == nullptr)
        return {};
    if (!value->IsArray())
        return std::unexpected(Error(std::format("{}: {} must be a list", label, key)));
    for (const JsonValue& item : value->Items())
    {
        if (!item.IsString())
            return std::unexpected(Error(std::format("{}: {} must hold only text", label, key)));
        out.emplace_back(item.AsString());
    }
    return {};
}

std::expected<RetroSystemCategory, Error> ParseCategory(std::string_view text, std::string_view label)
{
    for (const RetroSystemCategory category : {RetroSystemCategory::Console, RetroSystemCategory::Handheld, RetroSystemCategory::Computer,
                                               RetroSystemCategory::Arcade, RetroSystemCategory::Engine})
    {
        if (RetroSystemTable::CategoryName(category) == text)
            return category;
    }
    return std::unexpected(Error(std::format("{}: unknown Category '{}'", label, text)));
}

std::expected<RetroSystemInfo, Error> ReadEntry(const JsonValue& entry, std::size_t index)
{
    const std::string position = std::format("Systems entry {}", index + 1);
    if (!entry.IsObject())
        return std::unexpected(Error(std::format("{} is not an object", position)));

    RetroSystemInfo info;
    const JsonValue* idValue = entry.Find("Id");
    if (idValue == nullptr || !idValue->IsString() || idValue->AsString().empty())
        return std::unexpected(Error(std::format("{} has no Id", position)));
    info.id = std::string(idValue->AsString());
    if (!IsValidId(info.id))
        return std::unexpected(Error(std::format("{}: Id '{}' must use only a-z, 0-9, '_' and '-'", position, info.id)));
    const std::string label = std::format("System '{}'", info.id);

    const JsonValue* cacheId = entry.Find("CacheId");
    if (cacheId == nullptr)
        return std::unexpected(Error(std::format("{}: CacheId is missing", label)));
    if (auto read = ReadInt(entry, "CacheId", label, info.cacheId); !read)
        return std::unexpected(read.error());
    if (info.cacheId < 1)
        return std::unexpected(Error(std::format("{}: CacheId must be 1 or more", label)));

    std::string categoryText;
    if (auto read = ReadText(entry, "Category", label, categoryText); !read)
        return std::unexpected(read.error());
    const std::expected<RetroSystemCategory, Error> category = ParseCategory(categoryText, label);
    if (!category)
        return std::unexpected(category.error());
    info.category = *category;

    if (auto read = ReadText(entry, "DisplayName", label, info.displayName); !read)
        return std::unexpected(read.error());
    if (auto read = ReadText(entry, "Manufacturer", label, info.manufacturer); !read)
        return std::unexpected(read.error());
    if (auto read = ReadInt(entry, "ScreenScraperId", label, info.screenScraperId); !read)
        return std::unexpected(read.error());
    if (auto read = ReadTextList(entry, "LaunchBoxNames", label, info.launchBoxNames); !read)
        return std::unexpected(read.error());
    if (auto read = ReadTextList(entry, "BiosListNames", label, info.biosListNames); !read)
        return std::unexpected(read.error());
    if (auto read = ReadText(entry, "PixelcadeId", label, info.pixelcadeId); !read)
        return std::unexpected(read.error());
    if (auto read = ReadTextList(entry, "Extensions", label, info.extensions); !read)
        return std::unexpected(read.error());
    for (const std::string& extension : info.extensions)
    {
        if (!IsValidExtension(extension))
            return std::unexpected(Error(std::format("{}: extension '{}' must be lowercase and start with '.'", label, extension)));
    }
    if (auto read = ReadBool(entry, "IsArcade", label, info.isArcade); !read)
        return std::unexpected(read.error());
    if (auto read = ReadBool(entry, "UsesMameDeps", label, info.usesMameDeps); !read)
        return std::unexpected(read.error());
    return info;
}

} // namespace

std::string_view RetroSystemTable::CategoryName(RetroSystemCategory category)
{
    switch (category)
    {
    case RetroSystemCategory::Console: return "Console";
    case RetroSystemCategory::Handheld: return "Handheld";
    case RetroSystemCategory::Computer: return "Computer";
    case RetroSystemCategory::Arcade: return "Arcade";
    case RetroSystemCategory::Engine: return "Engine";
    }
    return "Console";
}

std::expected<RetroSystemTable, Error> RetroSystemTable::Load(const std::filesystem::path& file)
{
    const std::expected<std::string, Error> text = GenericData::FileUtil::ReadTextFile(file);
    if (!text)
        return std::unexpected(text.error());
    std::expected<RetroSystemTable, Error> table = LoadText(*text);
    if (!table)
    {
        Error error = table.error();
        error.WithLocation(file, 0);
        return std::unexpected(std::move(error));
    }
    return table;
}

std::expected<RetroSystemTable, Error> RetroSystemTable::LoadText(std::string_view text)
{
    const std::expected<JsonValue, Error> parsed = GenericData::JsonParser::Parse(text);
    if (!parsed)
        return std::unexpected(parsed.error());
    if (!parsed->IsObject())
        return std::unexpected(Error("The system table is not a JSON object"));

    const JsonValue* format = parsed->Find("$format");
    if (format == nullptr || !format->IsString() || format->AsString() != FormatName)
        return std::unexpected(Error(std::format("The system table's $format must be \"{}\"", FormatName)));
    const JsonValue* version = format == nullptr ? nullptr : parsed->Find("$formatVersion");
    if (version == nullptr || !version->IsNumber() || version->ToInt64() != FormatVersion)
        return std::unexpected(Error(std::format("The system table's $formatVersion must be {}", FormatVersion)));
    const JsonValue* systems = parsed->Find("Systems");
    if (systems == nullptr || !systems->IsArray())
        return std::unexpected(Error("The system table has no Systems list"));

    RetroSystemTable table;
    for (std::size_t index = 0; index < systems->Items().size(); ++index)
    {
        std::expected<RetroSystemInfo, Error> info = ReadEntry(systems->Items()[index], index);
        if (!info)
            return std::unexpected(info.error());
        if (table.m_byId.contains(info->id))
            return std::unexpected(Error(std::format("System '{}': the Id is used twice", info->id)));
        if (table.m_byCacheId.contains(info->cacheId))
        {
            return std::unexpected(Error(std::format("System '{}': CacheId {} is already used by '{}'", info->id, info->cacheId,
                                                     table.m_systems[table.m_byCacheId.at(info->cacheId)].id)));
        }
        table.m_byId.emplace(info->id, table.m_systems.size());
        table.m_byCacheId.emplace(info->cacheId, table.m_systems.size());
        table.m_systems.push_back(std::move(*info));
    }
    return table;
}

const RetroSystemInfo* RetroSystemTable::Find(std::string_view id) const
{
    const auto found = m_byId.find(std::string(id));
    return found == m_byId.end() ? nullptr : &m_systems[found->second];
}

const RetroSystemInfo* RetroSystemTable::FindByCacheId(int cacheId) const
{
    const auto found = m_byCacheId.find(cacheId);
    return found == m_byCacheId.end() ? nullptr : &m_systems[found->second];
}

const RetroSystemInfo* RetroSystemTable::FindByBiosListHeading(std::string_view heading) const
{
    const std::string key = BiosHeadingMatch::Key(heading);
    if (key.empty())
        return nullptr;
    for (const RetroSystemInfo& system : m_systems)
    {
        if (BiosHeadingMatch::MatchesListName(system, key))
            return &system;
    }
    for (const RetroSystemInfo& system : m_systems)
    {
        if (BiosHeadingMatch::Matches(system, key))
            return &system;
    }
    return nullptr;
}

std::string RetroSystemTable::DisplayName(std::string_view id) const
{
    const RetroSystemInfo* system = Find(id);
    if (system == nullptr || system->displayName.empty())
        return std::string(id);
    return system->displayName;
}

} // namespace RetroManager
