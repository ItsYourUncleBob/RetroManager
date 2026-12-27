#include "Scraper/Scrape/ScrapeSourceOrder.h"

namespace RetroManager
{

std::vector<MediaSource> ScrapeSourceOrder::For(ImageSource source)
{
    switch (source)
    {
    case ImageSource::ScreenScraperOnly:
        return {MediaSource::ScreenScraper};
    case ImageSource::LaunchBoxOnly:
        return {MediaSource::LaunchBox};
    case ImageSource::ScreenScraperFirst:
        return {MediaSource::ScreenScraper, MediaSource::LaunchBox};
    case ImageSource::PixelcadeOnly:
        return {};
    case ImageSource::LaunchBoxFirst:
    case ImageSource::Any:
    default:
        return {MediaSource::LaunchBox, MediaSource::ScreenScraper};
    }
}

std::vector<MediaSource> ScrapeSourceOrder::ForDimensionSearch(ImageSource source)
{
    switch (source)
    {
    case ImageSource::ScreenScraperOnly:
        return {MediaSource::ScreenScraper};
    case ImageSource::LaunchBoxOnly:
        return {MediaSource::LaunchBox};
    case ImageSource::PixelcadeOnly:
        return {};
    default:
        return {MediaSource::LaunchBox, MediaSource::ScreenScraper};
    }
}

} // namespace RetroManager
