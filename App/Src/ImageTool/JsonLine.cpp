#include "ImageTool/JsonLine.h"

#include <cmath>
#include <format>
#include <ostream>

#include "StringUtil.h"

namespace RetroManager
{

using GenericData::JsonValue;

std::string JsonLine::CleanUtf8(std::string_view text)
{
    if (GenericData::StringUtil::IsValidUtf8(text))
        return std::string(text);
    std::string result;
    result.reserve(text.size() + 8);
    std::size_t i = 0;
    while (i < text.size())
    {
        const unsigned char lead = static_cast<unsigned char>(text[i]);
        std::size_t length = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : (lead >> 3) == 0x1E ? 4 : 0;
        if (length != 0 && i + length <= text.size() && GenericData::StringUtil::IsValidUtf8(text.substr(i, length)))
        {
            result.append(text.substr(i, length));
            i += length;
        }
        else
        {
            result.append("\xEF\xBF\xBD");
            ++i;
        }
    }
    return result;
}

JsonLine& JsonLine::Add(std::string_view key, std::string_view text)
{
    m_members.emplace_back(std::string(key), JsonValue::String(CleanUtf8(text)));
    return *this;
}

JsonLine& JsonLine::Add(std::string_view key, std::int64_t number)
{
    m_members.emplace_back(std::string(key), JsonValue::Number(number));
    return *this;
}

JsonLine& JsonLine::Add(std::string_view key, std::uint64_t number)
{
    m_members.emplace_back(std::string(key), JsonValue::Number(std::to_string(number)));
    return *this;
}

JsonLine& JsonLine::AddSeconds(std::string_view key, double seconds)
{
    m_members.emplace_back(std::string(key), JsonValue::Number(std::format("{:.3f}", std::isfinite(seconds) ? seconds : 0.0)));
    return *this;
}

JsonLine& JsonLine::AddBool(std::string_view key, bool value)
{
    m_members.emplace_back(std::string(key), JsonValue::Bool(value));
    return *this;
}

JsonLine& JsonLine::AddObject(std::string_view key, const JsonLine& object)
{
    m_members.emplace_back(std::string(key), JsonValue::Object(object.m_members));
    return *this;
}

std::string JsonLine::ToText() const
{
    return JsonValue::Object(m_members).ToText(false);
}

void JsonLine::Write(std::ostream& out) const
{
    out << ToText() << '\n';
    out.flush();
}

} // namespace RetroManager
