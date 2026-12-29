#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "Scraper/ScreenScraper/ScreenScraperSystemMap.h"

using namespace RetroManager;

TEST_CASE("ScreenScraperSystemMap game media types")
{
    CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::Screenshot) == "ss");
    CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::BoxFront) == "box-2D");
    CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::BoxSpine) == "box-2D-side");
    CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::CartFront) == "support-2D");
    CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::Disc) == "support-2D");
    CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::Disc3D) == "support-3D");
    CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::ClearLogo) == "wheel");
    CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::Map) == "maps");
    CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::Bezel16x9) == "bezel-16-9");
    CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::GameSelectScreen).empty());
    CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::CartBack).empty());
    CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::Icon).empty());

    SUBCASE("fallback strings")
    {
        CHECK(ScreenScraperSystemMap::TypeStringsForGameMedia(GameImageMediaType::ClearLogo) == std::vector<std::string_view>{"wheel", "wheel-hd"});
        CHECK(ScreenScraperSystemMap::TypeStringsForGameMedia(GameImageMediaType::LogoHD) == std::vector<std::string_view>{"wheel-hd"});
        CHECK(ScreenScraperSystemMap::TypeStringsForGameMedia(GameImageMediaType::BoxFront) == std::vector<std::string_view>{"box-2D"});
        CHECK(ScreenScraperSystemMap::TypeStringsForGameMedia(GameImageMediaType::Poster).empty());
    }
    SUBCASE("every string maps back to a type that maps to it, or to a shared string")
    {
        for (int i = 0; i <= static_cast<int>(GameImageMediaType::Icon); ++i)
        {
            const auto type = static_cast<GameImageMediaType>(i);
            const std::string_view text = ScreenScraperSystemMap::TypeStringForGameMedia(type);
            if (text.empty())
                continue;
            GameImageMediaType back{};
            REQUIRE(ScreenScraperSystemMap::GameMediaTypeForTypeString(text, back));
            CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(back) == text);
        }
    }
    SUBCASE("videos and manuals have their own strings, and every medium of them maps back")
    {
        GameImageMediaType type{};
        REQUIRE(ScreenScraperSystemMap::GameMediaTypeForTypeString("video", type));
        CHECK(type == GameImageMediaType::Video);
        REQUIRE(ScreenScraperSystemMap::GameMediaTypeForTypeString("video-normalized", type));
        CHECK(type == GameImageMediaType::VideoNormalized);
        REQUIRE(ScreenScraperSystemMap::GameMediaTypeForTypeString("manuel", type));
        CHECK(type == GameImageMediaType::Manual);
        CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::Video) == "video");
        CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::VideoNormalized) == "video-normalized");
        CHECK(ScreenScraperSystemMap::TypeStringForGameMedia(GameImageMediaType::Manual) == "manuel");
    }
    SUBCASE("the ambiguous strings give the cartridge variants")
    {
        GameImageMediaType type{};
        REQUIRE(ScreenScraperSystemMap::GameMediaTypeForTypeString("support-2D", type));
        CHECK(type == GameImageMediaType::CartFront);
        REQUIRE(ScreenScraperSystemMap::GameMediaTypeForTypeString("support-3D", type));
        CHECK(type == GameImageMediaType::Cart3D);
        CHECK_FALSE(ScreenScraperSystemMap::GameMediaTypeForTypeString("video-unknown", type));
        CHECK_FALSE(ScreenScraperSystemMap::GameMediaTypeForTypeString("", type));
    }
}

TEST_CASE("ScreenScraperSystemMap system media types")
{
    CHECK(ScreenScraperSystemMap::TypeStringForSystemMedia(SystemImageMediaType::SystemLogo) == "logo-monochrome");
    CHECK(ScreenScraperSystemMap::TypeStringForSystemMedia(SystemImageMediaType::System3DRender) == "BoitierConsole3D");
    CHECK(ScreenScraperSystemMap::TypeStringForSystemMedia(SystemImageMediaType::SystemMarquee) == "screenmarquee");
    CHECK(ScreenScraperSystemMap::TypeStringForSystemMedia(SystemImageMediaType::SystemBanner).empty());
    CHECK(ScreenScraperSystemMap::TypeStringForSystemMedia(SystemImageMediaType::SystemDefault3DCart).empty());

    for (int i = 0; i <= static_cast<int>(SystemImageMediaType::SystemDefault3DCart); ++i)
    {
        const auto type = static_cast<SystemImageMediaType>(i);
        const std::string_view text = ScreenScraperSystemMap::TypeStringForSystemMedia(type);
        if (text.empty())
            continue;
        SystemImageMediaType back{};
        REQUIRE(ScreenScraperSystemMap::SystemMediaTypeForTypeString(text, back));
        CHECK(back == type);
    }
    SystemImageMediaType unused{};
    CHECK_FALSE(ScreenScraperSystemMap::SystemMediaTypeForTypeString("boitierconsole3d", unused));
}

TEST_CASE("ScreenScraperSystemMap regions")
{
    CHECK(ScreenScraperSystemMap::RegionCode(RegionEnum::World) == "wor");
    CHECK(ScreenScraperSystemMap::RegionCode(RegionEnum::NorthAmerica) == "us");
    CHECK(ScreenScraperSystemMap::RegionCode(RegionEnum::Europe) == "eu");
    CHECK(ScreenScraperSystemMap::RegionCode(RegionEnum::Japan) == "jp");
    CHECK(ScreenScraperSystemMap::RegionCode(RegionEnum::Any).empty());

    using R = RegionEnum;
    CHECK(ScreenScraperSystemMap::EffectiveRegionOrder({}) == std::vector<R>{R::World, R::NorthAmerica, R::Europe, R::Japan});
    CHECK(ScreenScraperSystemMap::EffectiveRegionOrder({R::Europe}) == std::vector<R>{R::Europe, R::World, R::NorthAmerica, R::Japan});
    CHECK(ScreenScraperSystemMap::EffectiveRegionOrder({R::Japan, R::World}) == std::vector<R>{R::Japan, R::World, R::NorthAmerica, R::Europe});
}
