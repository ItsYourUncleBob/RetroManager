#include "Scraper/Scrape/SlotConfigMatch.h"

#include "Data/Scraper/GameMediaSourceConfig.h"
#include "Data/Scraper/StaticFileFallback.h"
#include "Scraper/Media/MediaKinds.h"

namespace RetroManager
{

ImageSource SlotConfigMatch::Effective(ImageSource source, ImageSource projectDefault)
{
    if (source == ImageSource::Any)
        source = projectDefault;
    return source == ImageSource::Any ? ImageSource::LaunchBoxFirst : source;
}

bool SlotConfigMatch::Allows(ImageSource effective, MediaSource source)
{
    if (source == MediaSource::Unknown)
        return true;
    switch (effective)
    {
    case ImageSource::ScreenScraperOnly:
        return source == MediaSource::ScreenScraper;
    case ImageSource::LaunchBoxOnly:
        return source == MediaSource::LaunchBox;
    case ImageSource::PixelcadeOnly:
        return source == MediaSource::Pixelcade || source == MediaSource::Local;
    case ImageSource::Any:
    case ImageSource::ScreenScraperFirst:
    case ImageSource::LaunchBoxFirst:
    default:
        return source == MediaSource::ScreenScraper || source == MediaSource::LaunchBox;
    }
}

std::string SlotConfigMatch::SourceName(MediaSource source)
{
    switch (source)
    {
    case MediaSource::ScreenScraper: return "ScreenScraper";
    case MediaSource::LaunchBox: return "LaunchBox";
    case MediaSource::Local: return "Local";
    case MediaSource::Pixelcade: return "Pixelcade";
    default: return "Unknown";
    }
}

SlotConfigMatch::Result SlotConfigMatch::Check(const GameMediaSourceConfig& slot, ImageSource projectDefault, GameImageMediaType nodeType, MediaSource nodeSource)
{
    bool typeInChain = false;
    bool sourceAllowed = false;
    bool hasStaticFile = false;
    const auto level = [&](const GameMediaSourceConfig& config) {
        if (config.MediaType() != nodeType)
            return;
        typeInChain = true;
        // A video or a manual comes from ScreenScraper alone, whatever the slot's source says.
        if (Allows(MediaKinds::EffectiveSource(nodeType, Effective(config.Source(), projectDefault)), nodeSource))
            sourceAllowed = true;
    };
    level(slot);
    for (const auto& child : slot.Children())
    {
        if (const auto* game = dynamic_cast<const GameMediaSourceConfig*>(child.get()))
            level(*game);
        else if (dynamic_cast<const StaticFileFallback*>(child.get()) != nullptr)
            hasStaticFile = true;
    }

    Result result;
    if (nodeSource == MediaSource::Local)
    {
        // A local image is the product of the static file fallback; the type of such a node is the slot's own.
        if (hasStaticFile)
            return result;
        result.fits = false;
        result.reason = typeInChain ? "source Local no longer allowed" : "media type no longer in the chain";
        return result;
    }
    if (!typeInChain)
    {
        result.fits = false;
        result.reason = "media type no longer in the chain";
    }
    else if (!sourceAllowed)
    {
        result.fits = false;
        result.reason = "source " + SourceName(nodeSource) + " no longer allowed";
    }
    return result;
}

} // namespace RetroManager
