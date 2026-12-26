#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "Error.h"

namespace RetroManager
{

// Where a file of the image goes on this computer.
class ExtractDestination
{
public:
    ExtractDestination() = delete;

    // The parts of the destination below the target folder for `extract`: the whole share path, or with `flat` only the file name, or
    // without the first `strip` parts. An Error when nothing is left of the path.
    [[nodiscard]] static std::expected<std::vector<std::string>, GenericData::Error> Parts(std::string_view sharePath, bool flat, int strip);

    // The target folder and the parts joined; every part that is not plain on this computer is replaced (ExtractNames::Safe) and
    // `renamed` says that one was.
    [[nodiscard]] static std::filesystem::path Join(const std::filesystem::path& target, const std::vector<std::string>& parts, bool& renamed);

    // The path to give to the file functions: on Windows an absolute path of more than 240 characters gets the "\\?\" prefix (or
    // "\\?\UNC\" for a network path), which lifts the limit of 260; other paths are returned as they are.
    [[nodiscard]] static std::filesystem::path ForFileFunctions(const std::filesystem::path& path);
};

} // namespace RetroManager
