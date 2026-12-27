#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Data/RetroEnums.h"

namespace RetroManager
{

// The tables between the application's media and region enums and ScreenScraper's words. Pure functions over fixed tables. No
// instances. ScreenScraper's own system id of a system is in the system table (RetroSystemInfo::screenScraperId), not here.
class ScreenScraperSystemMap
{
public:
    ScreenScraperSystemMap() = delete;

    // ScreenScraper's "type" string of a game media type, or empty when it has none (GameSelectScreen, CartBack, Fanart* except
    // FanartBackground, Arcade*, Banner, Square, Poster, Icon ...). CartFront and Disc share "support-2D", Cart3D and Disc3D share
    // "support-3D": which one a console means depends on its media, which the caller knows.
    [[nodiscard]] static std::string_view TypeStringForGameMedia(GameImageMediaType type);

    // The type strings that may stand for a media type, the preferred first, then acceptable fallbacks: ClearLogo takes "wheel" and
    // then "wheel-hd" (many arcade games have only the HD wheel). The type string of the matched entry is the one to build the
    // download URL with. Empty when ScreenScraper has nothing for the type.
    [[nodiscard]] static std::vector<std::string_view> TypeStringsForGameMedia(GameImageMediaType type);

    // The media type of a type string. A bare "support-2D" / "support-3D" gives the cartridge variant (CartFront, Cart3D). False when
    // the string is not one the application collects.
    [[nodiscard]] static bool GameMediaTypeForTypeString(std::string_view typeString, GameImageMediaType& type);

    // The same for system media ("logo-monochrome", "photo", ..., "BoitierConsole3D" exactly so).
    [[nodiscard]] static std::string_view TypeStringForSystemMedia(SystemImageMediaType type);
    [[nodiscard]] static bool SystemMediaTypeForTypeString(std::string_view typeString, SystemImageMediaType& type);

    // ScreenScraper's region code of a region: "wor", "us", "eu", "jp"; Any gives "" (no constraint; an entry may have an empty region).
    [[nodiscard]] static std::string_view RegionCode(RegionEnum region);

    // The configured regions in their order, then World, NorthAmerica, Europe and Japan (ScreenScraper's recommended order) for those not
    // yet in it. Entries of any other region come after all of these: that is the caller's last step. Any in the configured list is
    // kept where it is.
    [[nodiscard]] static std::vector<RegionEnum> EffectiveRegionOrder(const std::vector<RegionEnum>& configured);
};

} // namespace RetroManager
