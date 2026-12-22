#pragma once

#include "Data/Scraper/MediaFallback.h"

namespace RetroManager
{

// A media candidate or slot for system media: MediaFallback plus the kind of system image wanted.
class SystemMediaSourceConfig : public MediaFallback
{
    GD_CLASS_ABSTRACT(SystemMediaSourceConfig, MediaFallback)

    GD_PROPERTY(SystemImageMediaType, MediaType, SystemImageMediaType::SystemLogo)
    GD_ATTR_GROUP(MediaType, "Candidate")
    GD_ATTR_TOOLTIP(MediaType, "The kind of system image to look for")

public:
    SystemMediaSourceConfig();
    ~SystemMediaSourceConfig() override;
};

} // namespace RetroManager
