#pragma once

#include <expected>
#include <filesystem>
#include <iosfwd>
#include <string>
#include <vector>

#include "Error.h"

namespace RetroManager
{

// Reads a list of share paths, one per line, UTF-8: blank lines and lines whose first non-blank character is '#' are ignored, a
// line end of CR LF is accepted, and so is a byte order mark at the start. Spaces at the ends of a line are removed.
class PathListReader
{
public:
    PathListReader() = delete;

    [[nodiscard]] static std::vector<std::string> ReadStream(std::istream& stream);
    [[nodiscard]] static std::expected<std::vector<std::string>, GenericData::Error> ReadFile(const std::filesystem::path& file);
};

} // namespace RetroManager
