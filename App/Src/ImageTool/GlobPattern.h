#pragma once

#include <string_view>

namespace RetroManager
{

// Glob patterns for share paths, matched without regard to case (ASCII letters). The path and the pattern are split at '/' and
// '\\' (both separate parts). In a part, '*' is any run of characters (also none) and '?' is one character, never a separator; a
// part that is exactly "**" stands for any number of whole parts, none included, so "**/*.zip" matches "a.zip" and "x/y/a.zip", and
// "media/**" matches "media" and everything below it. Characters are compared as UTF-8 bytes; '?' stands for one byte of a
// multi-byte character only when written for each byte, so use '*' to skip over such names.
class GlobPattern
{
public:
    GlobPattern() = delete;

    // Whether `path` (relative, no leading slash needed) matches the whole pattern.
    [[nodiscard]] static bool Matches(std::string_view pattern, std::string_view path);
};

} // namespace RetroManager
