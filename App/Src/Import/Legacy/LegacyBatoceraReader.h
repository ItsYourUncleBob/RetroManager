#pragma once

#include <expected>
#include <filesystem>
#include <string_view>

#include "Error.h"
#include "Import/Legacy/LegacyBatoceraProject.h"
#include "Import/Legacy/LegacyReport.h"

namespace RetroManager
{

// Reads a `.batoceraproj` file into plain values. The file is opened for reading only. Tolerant: an unknown class or property is counted in the report,
// a missing property takes the old tool's default; only a file that cannot be read, is not JSON or is not a BatoceraManager project is an Error.
class LegacyBatoceraReader
{
public:
    LegacyBatoceraReader() = delete;

    [[nodiscard]] static std::expected<LegacyBatoceraProject, GenericData::Error> Read(const std::filesystem::path& file, LegacyReport& report);
    // The same from the text of a file (tests); `file` is only used in messages.
    [[nodiscard]] static std::expected<LegacyBatoceraProject, GenericData::Error> ReadText(std::string_view text, const std::filesystem::path& file,
                                                                                         LegacyReport& report);
};

} // namespace RetroManager
