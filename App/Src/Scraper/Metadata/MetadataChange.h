#pragma once

#include <string>
#include <vector>

#include "Scraper/Metadata/MetadataField.h"
#include "Scraper/Metadata/MetadataSourceKind.h"

namespace RetroManager
{

// One field of one game that a scrape would set.
struct MetadataFieldChange
{
    MetadataField field = MetadataField::Description;
    // The new text (not for the rating) and the new rating (only for the rating).
    std::string text;
    float rating = 0.0f;
    // Where the value came from: the origin that is recorded for the field.
    MetadataSourceKind source = MetadataSourceKind::ScreenScraper;
};

} // namespace RetroManager
