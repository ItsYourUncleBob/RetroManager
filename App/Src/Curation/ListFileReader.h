#pragma once

#include <expected>
#include <filesystem>
#include <string_view>

#include "Curation/ListFile.h"
#include "Error.h"

namespace RetroManager
{

// Reads the list files of Filter By List File: a text file with one game per line, best game first (the line order is the ranking). A line
// that starts with '#' (after spaces) is a comment and an empty line is ignored. ':' on a line separates the titles one game is known by
// ("Game Name: Other Name"), so a title cannot contain a colon. Bytes are read as UTF-8 with or without a byte order mark (or UTF-16 with
// one; bytes that are not valid UTF-8 are read as Windows-1252); a line ends at LF, CRLF or CR.
class ListFileReader
{
public:
    ListFileReader() = delete;

    [[nodiscard]] static std::expected<ListFile, GenericData::Error> Read(const std::filesystem::path& file);
    [[nodiscard]] static ListFile Parse(std::string_view bytes);
};

} // namespace RetroManager
