#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace RetroManager
{

// A hash for string keys that lets a set or map of std::string be searched with a std::string_view (no temporary string).
struct IdentifyStringHash
{
    using is_transparent = void;
    std::size_t operator()(std::string_view text) const { return std::hash<std::string_view>()(text); }
    std::size_t operator()(const std::string& text) const { return std::hash<std::string_view>()(text); }
    std::size_t operator()(const char* text) const { return std::hash<std::string_view>()(text); }
};

} // namespace RetroManager
