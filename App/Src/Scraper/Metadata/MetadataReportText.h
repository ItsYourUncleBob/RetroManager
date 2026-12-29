#pragma once

#include <string>

#include "Scraper/Metadata/MetadataReport.h"

namespace RetroManager
{

// The report as text for the Output panel (lines separated by LF). Never holds a credential or a URL. No instances.
class MetadataReportText
{
public:
    MetadataReportText() = delete;

    [[nodiscard]] static std::string Format(const MetadataReport& report);
    // The one-line summary ("Scrape Metadata: 120 games changed, 340 fields filled (ScreenScraper 300, LaunchBox 40); 12 games nothing was found for").
    [[nodiscard]] static std::string Summary(const MetadataReport& report);
};

} // namespace RetroManager
