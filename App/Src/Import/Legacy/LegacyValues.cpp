#include "Import/Legacy/LegacyValues.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>

#include "StringUtil.h"

namespace RetroManager
{

using GenericData::JsonValue;
using GenericData::StringUtil;

namespace
{

bool ParseUnsigned(std::string_view text, int base, std::uint64_t& out)
{
    if (text.empty())
        return false;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out, base);
    return error == std::errc() && end == text.data() + text.size();
}

} // namespace

std::string LegacyValues::Text(const JsonValue* value)
{
    if (value == nullptr)
        return {};
    switch (value->GetKind())
    {
    case JsonValue::Kind::String: return std::string(value->AsString());
    case JsonValue::Kind::Number: return std::string(value->NumberText());
    case JsonValue::Kind::Bool: return value->AsBool() ? "true" : "false";
    default: return {};
    }
}

bool LegacyValues::Bool(const JsonValue* value, bool fallback)
{
    if (value == nullptr)
        return fallback;
    switch (value->GetKind())
    {
    case JsonValue::Kind::Bool: return value->AsBool();
    case JsonValue::Kind::Number: return value->ToDouble().value_or(0.0) != 0.0;
    case JsonValue::Kind::String:
    {
        const std::string text = StringUtil::ToLowerAscii(StringUtil::Trim(value->AsString()));
        if (text == "true" || text == "1" || text == "yes")
            return true;
        if (text == "false" || text == "0" || text == "no")
            return false;
        return fallback;
    }
    default: return fallback;
    }
}

double LegacyValues::Double(const JsonValue* value, double fallback)
{
    if (value == nullptr)
        return fallback;
    if (value->IsNumber())
        return value->ToDouble().value_or(fallback);
    if (value->IsString())
    {
        const std::string text(StringUtil::Trim(value->AsString()));
        if (text.empty())
            return fallback;
        double parsed = 0.0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), parsed);
        if (error == std::errc() && end == text.data() + text.size())
            return parsed;
    }
    return fallback;
}

float LegacyValues::Float(const JsonValue* value, float fallback)
{
    return static_cast<float>(Double(value, static_cast<double>(fallback)));
}

std::int32_t LegacyValues::Int(const JsonValue* value, std::int32_t fallback)
{
    const double number = Double(value, std::numeric_limits<double>::quiet_NaN());
    if (std::isnan(number) || number < static_cast<double>(std::numeric_limits<std::int32_t>::min()) ||
        number > static_cast<double>(std::numeric_limits<std::int32_t>::max()))
        return fallback;
    return static_cast<std::int32_t>(number);
}

std::uint64_t LegacyValues::UInt64(const JsonValue* value, std::uint64_t fallback)
{
    if (value == nullptr)
        return fallback;
    if (value->IsNumber())
        return value->ToUInt64().value_or(fallback);
    if (!value->IsString())
        return fallback;
    const std::string_view text = StringUtil::Trim(value->AsString());
    std::uint64_t parsed = 0;
    if (text.size() > 2 && (text.starts_with("0x") || text.starts_with("0X")))
        return ParseUnsigned(text.substr(2), 16, parsed) ? parsed : fallback;
    return ParseUnsigned(text, 10, parsed) ? parsed : fallback;
}

std::uint64_t LegacyValues::Id(const JsonValue* value)
{
    if (value == nullptr)
        return 0;
    if (value->IsNumber())
        return value->ToUInt64().value_or(0);
    if (!value->IsString())
        return 0;
    std::string text;
    for (const char c : value->AsString())
    {
        if (c != '-' && c != '{' && c != '}' && c != '_')
            text += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    std::uint64_t parsed = 0;
    if (text.starts_with("0X"))
        return ParseUnsigned(std::string_view(text).substr(2), 16, parsed) ? parsed : 0;
    if (ParseUnsigned(text, 10, parsed))
        return parsed;
    if (text.size() == 32)
        return ParseUnsigned(std::string_view(text).substr(16), 16, parsed) ? parsed : 0;
    return ParseUnsigned(text, 16, parsed) ? parsed : 0;
}

std::optional<GenericData::Vector2> LegacyValues::Point(const JsonValue* value)
{
    if (value == nullptr)
        return std::nullopt;
    if (value->IsObject())
    {
        const JsonValue* x = value->Find("x");
        const JsonValue* y = value->Find("y");
        if (x == nullptr && y == nullptr)
            return std::nullopt;
        return GenericData::Vector2{Float(x, 0.0f), Float(y, 0.0f)};
    }
    if (value->IsString())
    {
        const std::vector<std::string_view> parts = StringUtil::Split(value->AsString(), ',');
        if (parts.size() >= 2)
        {
            const JsonValue x = JsonValue::String(std::string(StringUtil::Trim(parts[0])));
            const JsonValue y = JsonValue::String(std::string(StringUtil::Trim(parts[1])));
            return GenericData::Vector2{Float(&x, 0.0f), Float(&y, 0.0f)};
        }
    }
    return std::nullopt;
}

std::vector<std::string> LegacyValues::TextList(const JsonValue* value)
{
    std::vector<std::string> list;
    if (value == nullptr || !value->IsArray())
        return list;
    for (const JsonValue& item : value->Items())
        list.push_back(Text(&item));
    return list;
}

const JsonValue* LegacyValues::Member(const JsonValue& object, std::string_view key)
{
    return object.IsObject() ? object.Find(key) : nullptr;
}

} // namespace RetroManager
