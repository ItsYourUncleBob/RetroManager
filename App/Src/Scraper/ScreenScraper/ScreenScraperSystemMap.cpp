#include "Scraper/ScreenScraper/ScreenScraperSystemMap.h"

#include <algorithm>
#include <array>

namespace RetroManager
{

namespace
{

struct GameEntry
{
    GameImageMediaType type;
    std::string_view text;
};

// Types the application collects. Types with two meanings are listed once, for the first of them (see GameMediaTypeForTypeString).
constexpr std::array GameTable = {
    GameEntry{GameImageMediaType::Screenshot, "ss"},
    GameEntry{GameImageMediaType::TitleScreen, "sstitle"},
    GameEntry{GameImageMediaType::BoxFront, "box-2D"},
    GameEntry{GameImageMediaType::BoxBack, "box-2D-back"},
    GameEntry{GameImageMediaType::BoxSpine, "box-2D-side"},
    GameEntry{GameImageMediaType::Box3D, "box-3D"},
    GameEntry{GameImageMediaType::BoxTexture, "box-texture"},
    GameEntry{GameImageMediaType::CartFront, "support-2D"},
    GameEntry{GameImageMediaType::Cart3D, "support-3D"},
    GameEntry{GameImageMediaType::MediaTexture, "support-texture"},
    GameEntry{GameImageMediaType::ClearLogo, "wheel"},
    GameEntry{GameImageMediaType::LogoHD, "wheel-hd"},
    GameEntry{GameImageMediaType::WheelCarbon, "wheel-carbon"},
    GameEntry{GameImageMediaType::WheelSteel, "wheel-steel"},
    GameEntry{GameImageMediaType::SteamGrid, "steamgrid"},
    GameEntry{GameImageMediaType::Marquee, "marquee"},
    GameEntry{GameImageMediaType::ScreenMarquee, "screenmarquee"},
    GameEntry{GameImageMediaType::ScreenMarqueeSmall, "screenmarqueesmall"},
    GameEntry{GameImageMediaType::FanartBackground, "fanart"},
    GameEntry{GameImageMediaType::FlyerFront, "flyer"},
    GameEntry{GameImageMediaType::MixV1, "mixrbv1"},
    GameEntry{GameImageMediaType::MixV2, "mixrbv2"},
    GameEntry{GameImageMediaType::Bezel16x9, "bezel-16-9"},
    GameEntry{GameImageMediaType::Bezel4x3, "bezel-4-3"},
    GameEntry{GameImageMediaType::Map, "maps"},
    // Not pictures (MediaKinds): files that are downloaded to the cache and never decoded. "manuel" is the French spelling ScreenScraper uses.
    GameEntry{GameImageMediaType::Video, "video"},
    GameEntry{GameImageMediaType::VideoNormalized, "video-normalized"},
    GameEntry{GameImageMediaType::Manual, "manuel"},
};

struct SystemEntry
{
    SystemImageMediaType type;
    std::string_view text;
};

constexpr std::array SystemTable = {
    SystemEntry{SystemImageMediaType::SystemLogo, "logo-monochrome"},
    SystemEntry{SystemImageMediaType::SystemLogoSvg, "logo-svg"},
    SystemEntry{SystemImageMediaType::SystemLogoMonochromeSvg, "logo-monochrome-svg"},
    SystemEntry{SystemImageMediaType::SystemWheel, "wheel"},
    SystemEntry{SystemImageMediaType::SystemPhoto, "photo"},
    SystemEntry{SystemImageMediaType::SystemController, "controller"},
    SystemEntry{SystemImageMediaType::SystemIllustration, "illustration"},
    SystemEntry{SystemImageMediaType::System3DRender, "BoitierConsole3D"},
    SystemEntry{SystemImageMediaType::SystemBackground, "background"},
    SystemEntry{SystemImageMediaType::SystemMarquee, "screenmarquee"},
};

} // namespace

std::string_view ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType type)
{
    // The second meanings of "support-2D" and "support-3D": disc label and disc render.
    if (type == GameImageMediaType::Disc)
        return "support-2D";
    if (type == GameImageMediaType::Disc3D)
        return "support-3D";
    for (const GameEntry& entry : GameTable)
    {
        if (entry.type == type)
            return entry.text;
    }
    return {};
}

std::vector<std::string_view> ScreenScraperSystemMap::TypeStringsForGameMedia(GameImageMediaType type)
{
    const std::string_view primary = TypeStringForGameMedia(type);
    if (primary.empty())
        return {};
    std::vector<std::string_view> result{primary};
    // "wheel-hd" is the same transparent logo at a higher resolution, and for some games the only one. wheel-carbon and wheel-steel put
    // the logo on an opaque plate, so they are not clear logos and are not accepted.
    if (type == GameImageMediaType::ClearLogo)
        result.push_back("wheel-hd");
    return result;
}

bool ScreenScraperSystemMap::GameMediaTypeForTypeString(std::string_view typeString, GameImageMediaType& type)
{
    for (const GameEntry& entry : GameTable)
    {
        if (entry.text == typeString)
        {
            type = entry.type;
            return true;
        }
    }
    return false;
}

std::string_view ScreenScraperSystemMap::TypeStringForSystemMedia(SystemImageMediaType type)
{
    for (const SystemEntry& entry : SystemTable)
    {
        if (entry.type == type)
            return entry.text;
    }
    return {};
}

bool ScreenScraperSystemMap::SystemMediaTypeForTypeString(std::string_view typeString, SystemImageMediaType& type)
{
    for (const SystemEntry& entry : SystemTable)
    {
        if (entry.text == typeString)
        {
            type = entry.type;
            return true;
        }
    }
    return false;
}

std::string_view ScreenScraperSystemMap::RegionCode(RegionEnum region)
{
    switch (region)
    {
    case RegionEnum::World: return "wor";
    case RegionEnum::NorthAmerica: return "us";
    case RegionEnum::Europe: return "eu";
    case RegionEnum::Japan: return "jp";
    case RegionEnum::Any: break;
    }
    return {};
}

std::vector<RegionEnum> ScreenScraperSystemMap::EffectiveRegionOrder(const std::vector<RegionEnum>& configured)
{
    std::vector<RegionEnum> order = configured;
    for (const RegionEnum region : {RegionEnum::World, RegionEnum::NorthAmerica, RegionEnum::Europe, RegionEnum::Japan})
    {
        if (std::find(order.begin(), order.end(), region) == order.end())
            order.push_back(region);
    }
    return order;
}

} // namespace RetroManager
