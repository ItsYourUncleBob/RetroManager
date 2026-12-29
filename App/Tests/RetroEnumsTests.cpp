// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "Data/RetroEnums.h"
#include "EnumTypeHandler.h"
#include "GDClassRegistry.h"

using namespace GenericData;
using namespace RetroManager;

namespace
{

// The registered entries of an enum must be exactly `names`, with the values 0, 1, 2 ... in that order.
void CheckPinned(const char* enumName, const std::vector<std::string>& names)
{
    const auto* handler = dynamic_cast<const EnumTypeHandler*>(&GDClassRegistry::EnumHandler(enumName));
    REQUIRE(handler != nullptr);
    REQUIRE_MESSAGE(handler->Entries().size() == names.size(), enumName);
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        CHECK_MESSAGE(handler->Entries()[i].name == names[i], enumName << " entry " << i);
        CHECK_MESSAGE(handler->Entries()[i].value == static_cast<std::int64_t>(i), enumName << " entry " << names[i]);
    }
}

} // namespace

TEST_CASE("Scrape cache enums keep the integers of the old cache (survey 4.2)")
{
    SUBCASE("GameImageMediaType 0..47")
    {
        CheckPinned("GameImageMediaType",
                    {"Screenshot", "TitleScreen", "GameSelectScreen", "GameOverScreen", "HighScoreScreen", "BoxFront", "BoxBack", "BoxSpine",
                     "Box3D", "BoxTexture", "CartFront", "CartBack", "Cart3D", "Disc", "Disc3D", "MediaTexture", "ClearLogo", "LogoHD",
                     "WheelCarbon", "WheelSteel", "SteamGrid", "Marquee", "ScreenMarquee", "ScreenMarqueeSmall", "FanartBackground",
                     "FanartBoxFront", "FanartBoxBack", "FanartCartFront", "FanartCartBack", "FanartDisc", "FlyerFront", "FlyerBack",
                     "ArcadeCabinet", "ArcadeControlPanel", "ArcadeControlsInfo", "ArcadeCircuitBoard", "MixV1", "MixV2", "Bezel16x9",
                     "Bezel4x3", "Map", "Banner", "Square", "Poster", "Icon", "Video", "VideoNormalized", "Manual"});
        CHECK(static_cast<int>(GameImageMediaType::BoxFront) == 5);
        CHECK(static_cast<int>(GameImageMediaType::Icon) == 44);
        CHECK(static_cast<int>(GameImageMediaType::Video) == 45);
        CHECK(static_cast<int>(GameImageMediaType::VideoNormalized) == 46);
        CHECK(static_cast<int>(GameImageMediaType::Manual) == 47);
    }
    SUBCASE("SystemImageMediaType 0..14")
    {
        CheckPinned("SystemImageMediaType",
                    {"SystemLogo", "SystemLogoSvg", "SystemLogoMonochromeSvg", "SystemWheel", "SystemPhoto", "SystemController",
                     "SystemIllustration", "System3DRender", "SystemBackground", "SystemBanner", "SystemMarquee", "SystemDefaultBox",
                     "SystemDefaultCart", "SystemDefault3DBox", "SystemDefault3DCart"});
        CHECK(static_cast<int>(SystemImageMediaType::SystemDefault3DCart) == 14);
    }
    SUBCASE("MediaSource: Unknown, ScreenScraper, LaunchBox, Local, then the new Pixelcade")
    {
        CheckPinned("MediaSource", {"Unknown", "ScreenScraper", "LaunchBox", "Local", "Pixelcade"});
        CHECK(static_cast<int>(MediaSource::Local) == 3);
        CHECK(static_cast<int>(MediaSource::Pixelcade) == 4);
    }
    SUBCASE("RegionEnum 0..4")
    {
        CheckPinned("RegionEnum", {"Any", "World", "NorthAmerica", "Europe", "Japan"});
        CHECK(static_cast<int>(RegionEnum::Japan) == 4);
    }
}

TEST_CASE("The origin and the dump status are stored by name; new entries are appended")
{
    CheckPinned("MetadataOrigin", {"Source", "Scraped", "User", "Identified", "ScrapedScreenScraper", "ScrapedLaunchBox"});
    CHECK(static_cast<int>(MetadataOrigin::Identified) == 3);
    CHECK(static_cast<int>(MetadataOrigin::ScrapedLaunchBox) == 5);
    CheckPinned("DumpStatus", {"NotChecked", "Known", "Unknown"});
}
