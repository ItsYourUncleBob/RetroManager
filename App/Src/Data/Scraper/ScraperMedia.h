#pragma once

#include "Data/RetroDataBase.h"
#include "Data/RetroEnums.h"

namespace RetroManager
{

// Identity and storage fields of every scraped media record; they mirror the scrape cache record (was RetroScraperMedia).
class ScraperMedia : public GDItem
{
    GD_CLASS_ABSTRACT(ScraperMedia, GDItem)

    GD_PROPERTY(std::string, SourceUrl, "")
    GD_ATTR_READONLY(SourceUrl)
    GD_ATTR_GROUP(SourceUrl, "Media")
    GD_ATTR_TOOLTIP(SourceUrl, "Original download URL (LaunchBox's unique key; for ScreenScraper the CRC is the stable key)")
    GD_PROPERTY(std::string, Crc, "")
    GD_ATTR_READONLY(Crc)
    GD_ATTR_GROUP(Crc, "Media")
    GD_ATTR_TOOLTIP(Crc, "CRC32 from the scraper source (the primary unique key for ScreenScraper)")
    GD_PROPERTY(std::string, Region, "")
    GD_ATTR_READONLY(Region)
    GD_ATTR_GROUP(Region, "Media")
    GD_ATTR_TOOLTIP(Region, "Region code as returned by the source (for example us or North America)")
    GD_PROPERTY(std::string, StorageLocation, "")
    GD_ATTR_READONLY(StorageLocation)
    GD_ATTR_GROUP(StorageLocation, "Media")
    GD_ATTR_TOOLTIP(StorageLocation, "Path of the file relative to the system's folder in the scrape cache (for example gameName/BoxFront.png), or an absolute path to a local file used in place")
    GD_PROPERTY(std::uint64_t, FileSize, 0)
    GD_ATTR_READONLY(FileSize)
    GD_ATTR_GROUP(FileSize, "Media")
    GD_ATTR_TOOLTIP(FileSize, "File size in bytes")
    GD_PROPERTY(MediaSource, Source, MediaSource::Unknown)
    GD_ATTR_READONLY(Source)
    GD_ATTR_GROUP(Source, "Media")
    GD_ATTR_TOOLTIP(Source, "Which scraper produced this file")

public:
    ScraperMedia();
    ~ScraperMedia() override;
};

} // namespace RetroManager
