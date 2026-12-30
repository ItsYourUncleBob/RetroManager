#pragma once

#include <expected>
#include <filesystem>
#include <string_view>

#include "Error.h"
#include "Import/Legacy/LegacyReport.h"
#include "Import/Legacy/LegacyScraperProject.h"

namespace RetroManager
{

// Reads a `.scraperproj` file: the configuration and the mixes as object trees, the scraped systems, games and media as plain values. The file is
// opened for reading only. Tolerant like LegacyBatoceraReader; an Error only for a file that cannot be read, is not JSON or is not a RetroScraper
// project.
class LegacyScraperReader
{
public:
    LegacyScraperReader() = delete;

    [[nodiscard]] static std::expected<LegacyScraperProject, GenericData::Error> Read(const std::filesystem::path& file, LegacyReport& report);
    [[nodiscard]] static std::expected<LegacyScraperProject, GenericData::Error> ReadText(std::string_view text, const std::filesystem::path& file,
                                                                                        LegacyReport& report);
};

} // namespace RetroManager
