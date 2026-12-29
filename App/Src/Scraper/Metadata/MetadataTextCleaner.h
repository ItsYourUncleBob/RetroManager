#pragma once

#include <string>
#include <string_view>

namespace RetroManager
{

// Makes the text a source gave fit a game field: HTML entities decoded (the five of XML, `&nbsp;` and numeric references; one pass, so
// "&amp;lt;" becomes "&lt;"; an unknown or malformed entity stays as written), CRLF and CR turned into LF, control characters other than LF
// and TAB dropped, leading and trailing white space removed. Nothing is invented: a text that is empty afterwards is empty. No instances.
class MetadataTextCleaner
{
public:
    MetadataTextCleaner() = delete;

    [[nodiscard]] static std::string Clean(std::string_view text);
    // Decodes entities only.
    [[nodiscard]] static std::string DecodeEntities(std::string_view text);
};

} // namespace RetroManager
