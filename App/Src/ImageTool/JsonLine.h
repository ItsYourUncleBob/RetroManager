#pragma once

#include <cstdint>
#include <iosfwd>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "JsonValue.h"

namespace RetroManager
{

// One JSON object written on one line (UTF-8, compact, keys in the order they were added), for the output of RetroImageTool. Text
// that is not valid UTF-8 (an ext4 name can be any bytes) has each bad byte replaced by U+FFFD, so that the line is always valid JSON.
class JsonLine
{
public:
    JsonLine& Add(std::string_view key, std::string_view text);
    JsonLine& Add(std::string_view key, const char* text) { return Add(key, std::string_view(text)); }
    JsonLine& Add(std::string_view key, std::int64_t number);
    JsonLine& Add(std::string_view key, std::uint64_t number);
    JsonLine& Add(std::string_view key, int number) { return Add(key, static_cast<std::int64_t>(number)); }
    JsonLine& AddSeconds(std::string_view key, double seconds);
    JsonLine& AddBool(std::string_view key, bool value);
    // A nested object (the summary).
    JsonLine& AddObject(std::string_view key, const JsonLine& object);

    // The object as one line of text, without the line end.
    [[nodiscard]] std::string ToText() const;
    // Writes the line, the line end and flushes, so that a script reading the pipe sees it at once.
    void Write(std::ostream& out) const;

    // The text with every invalid UTF-8 byte replaced by U+FFFD.
    [[nodiscard]] static std::string CleanUtf8(std::string_view text);

private:
    std::vector<GenericData::JsonValue::Member> m_members;
};

} // namespace RetroManager
