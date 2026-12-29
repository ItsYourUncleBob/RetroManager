#include "Scraper/Metadata/MetadataSourceOrder.h"

namespace RetroManager
{

std::vector<MetadataSourceKind> MetadataSourceOrder::For(ImageSource choice)
{
    switch (choice)
    {
    case ImageSource::ScreenScraperOnly: return {MetadataSourceKind::ScreenScraper};
    case ImageSource::LaunchBoxOnly: return {MetadataSourceKind::LaunchBox};
    case ImageSource::LaunchBoxFirst: return {MetadataSourceKind::LaunchBox, MetadataSourceKind::ScreenScraper};
    case ImageSource::ScreenScraperFirst:
    case ImageSource::Any:
    case ImageSource::PixelcadeOnly:
        break;
    }
    return {MetadataSourceKind::ScreenScraper, MetadataSourceKind::LaunchBox};
}

ImageSource MetadataSourceOrder::Effective(ImageSource systemChoice, ImageSource projectChoice)
{
    return systemChoice != ImageSource::Any ? systemChoice : projectChoice;
}

} // namespace RetroManager
