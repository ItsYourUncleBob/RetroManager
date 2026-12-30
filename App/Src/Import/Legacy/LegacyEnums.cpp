#include "Import/Legacy/LegacyEnums.h"

#include <map>
#include <string>
#include <unordered_map>

#include "GDClassRegistry.h"
#include "Import/Legacy/LegacyValues.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::GDClassRegistry;
using GenericData::JsonValue;
using GenericData::StringUtil;

namespace
{

struct EnumNames
{
    std::unordered_map<std::string, std::int64_t> byName; // lower case
    std::int64_t count = 0;
};

const EnumNames* Find(std::string_view enumName)
{
    static std::map<std::string, EnumNames, std::less<>> s_cache;
    if (const auto found = s_cache.find(enumName); found != s_cache.end())
        return &found->second;
    for (const GenericData::GDNativeEnum& native : GDClassRegistry::Instance().Enums())
    {
        if (native.name != enumName)
            continue;
        EnumNames names;
        for (const GenericData::EnumEntry& entry : native.entries)
        {
            names.byName.emplace(StringUtil::ToLowerAscii(entry.name), entry.value);
            ++names.count;
        }
        return &s_cache.emplace(std::string(enumName), std::move(names)).first->second;
    }
    return nullptr;
}

} // namespace

std::optional<std::int64_t> LegacyEnums::ParseName(std::string_view enumName, std::string_view name)
{
    const EnumNames* names = Find(enumName);
    if (names == nullptr)
        return std::nullopt;
    std::string_view text = StringUtil::Trim(name);
    if (text.empty())
        return std::nullopt;
    // The whole name first, then without the old tools' prefix ("kBoxFront": a k before the name).
    auto found = names->byName.find(StringUtil::ToLowerAscii(text));
    if (found == names->byName.end() && text.size() > 1 && (text[0] == 'k' || text[0] == 'K'))
        found = names->byName.find(StringUtil::ToLowerAscii(text.substr(1)));
    if (found == names->byName.end())
        return std::nullopt;
    return found->second;
}

std::optional<std::int64_t> LegacyEnums::Parse(std::string_view enumName, const JsonValue* value)
{
    if (value == nullptr)
        return std::nullopt;
    if (value->IsNumber())
    {
        const EnumNames* names = Find(enumName);
        const std::optional<std::int64_t> number = value->ToInt64();
        if (names == nullptr || !number || *number < 0 || *number >= names->count)
            return std::nullopt;
        return number;
    }
    if (value->IsString())
        return ParseName(enumName, value->AsString());
    return std::nullopt;
}

std::vector<std::int64_t> LegacyEnums::ParseList(std::string_view enumName, const JsonValue* value, std::size_t& unknown)
{
    std::vector<std::int64_t> list;
    if (value == nullptr || !value->IsArray())
        return list;
    for (const JsonValue& item : value->Items())
    {
        if (const std::optional<std::int64_t> parsed = Parse(enumName, &item))
            list.push_back(*parsed);
        else
            ++unknown;
    }
    return list;
}

} // namespace RetroManager
