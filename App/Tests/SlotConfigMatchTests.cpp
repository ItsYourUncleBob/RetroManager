// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include "Data/Scraper/ScraperGameMediaConfig.h"
#include "Data/Scraper/ScraperGameMediaFallback.h"
#include "Data/Scraper/StaticFileFallback.h"
#include "GDRegistry.h"
#include "Vector.h"
#include "Scraper/Scrape/SlotConfigMatch.h"

using namespace RetroManager;
using namespace GenericData;

namespace
{

template <class T>
T* Make(GDItem& parent, const std::string& name)
{
    std::unique_ptr<T> created = GDRegistry::Instance().Create<T>(CreateMode::New);
    created->SetName(name);
    T* raw = created.get();
    REQUIRE(parent.AddChild(std::move(created)).has_value());
    return raw;
}

std::unique_ptr<ScraperGameMediaConfig> Slot(GameImageMediaType type, ImageSource source)
{
    auto slot = GDRegistry::Instance().Create<ScraperGameMediaConfig>(CreateMode::New);
    slot->SetName("Slot");
    slot->SetMediaType(type);
    slot->SetSource(source);
    return slot;
}

} // namespace

TEST_CASE("SlotConfigMatch: which node sources each Source value allows")
{
    const MediaSource screenScraper = MediaSource::ScreenScraper;
    const MediaSource launchBox = MediaSource::LaunchBox;
    CHECK(SlotConfigMatch::Allows(ImageSource::ScreenScraperOnly, screenScraper));
    CHECK_FALSE(SlotConfigMatch::Allows(ImageSource::ScreenScraperOnly, launchBox));
    CHECK(SlotConfigMatch::Allows(ImageSource::LaunchBoxOnly, launchBox));
    CHECK_FALSE(SlotConfigMatch::Allows(ImageSource::LaunchBoxOnly, screenScraper));
    for (const ImageSource both : {ImageSource::Any, ImageSource::ScreenScraperFirst, ImageSource::LaunchBoxFirst})
    {
        CHECK(SlotConfigMatch::Allows(both, screenScraper));
        CHECK(SlotConfigMatch::Allows(both, launchBox));
        CHECK_FALSE(SlotConfigMatch::Allows(both, MediaSource::Pixelcade));
    }
    CHECK(SlotConfigMatch::Allows(ImageSource::PixelcadeOnly, MediaSource::Pixelcade));
    CHECK_FALSE(SlotConfigMatch::Allows(ImageSource::PixelcadeOnly, screenScraper));
    // A node of an imported project with no known source is never judged.
    CHECK(SlotConfigMatch::Allows(ImageSource::LaunchBoxOnly, MediaSource::Unknown));
    // Any is the project's default, and that (when it is Any too) is LaunchBoxFirst.
    CHECK(SlotConfigMatch::Effective(ImageSource::Any, ImageSource::ScreenScraperOnly) == ImageSource::ScreenScraperOnly);
    CHECK(SlotConfigMatch::Effective(ImageSource::Any, ImageSource::Any) == ImageSource::LaunchBoxFirst);
    CHECK(SlotConfigMatch::Effective(ImageSource::LaunchBoxOnly, ImageSource::ScreenScraperOnly) == ImageSource::LaunchBoxOnly);
}

TEST_CASE("SlotConfigMatch: a node fits when its type is in the chain and some level of that type allows its source")
{
    auto slot = Slot(GameImageMediaType::ClearLogo, ImageSource::LaunchBoxOnly);
    CHECK(SlotConfigMatch::Check(*slot, ImageSource::Any, GameImageMediaType::ClearLogo, MediaSource::LaunchBox).fits);

    const SlotConfigMatch::Result source = SlotConfigMatch::Check(*slot, ImageSource::Any, GameImageMediaType::ClearLogo, MediaSource::ScreenScraper);
    CHECK_FALSE(source.fits);
    CHECK(source.reason == "source ScreenScraper no longer allowed");

    const SlotConfigMatch::Result type = SlotConfigMatch::Check(*slot, ImageSource::Any, GameImageMediaType::BoxFront, MediaSource::LaunchBox);
    CHECK_FALSE(type.fits);
    CHECK(type.reason == "media type no longer in the chain");

    // A fallback of the node's type, with its own source, is a level too.
    auto* fallback = Make<ScraperGameMediaFallback>(*slot, "Box Fallback");
    fallback->SetMediaType(GameImageMediaType::BoxFront);
    fallback->SetSource(ImageSource::ScreenScraperOnly);
    CHECK(SlotConfigMatch::Check(*slot, ImageSource::Any, GameImageMediaType::BoxFront, MediaSource::ScreenScraper).fits);
    // ... but its type is judged with its own source: the box from LaunchBox is not allowed by any level of the box type.
    const SlotConfigMatch::Result wrongLevel = SlotConfigMatch::Check(*slot, ImageSource::Any, GameImageMediaType::BoxFront, MediaSource::LaunchBox);
    CHECK_FALSE(wrongLevel.fits);
    CHECK(wrongLevel.reason == "source LaunchBox no longer allowed");
}

TEST_CASE("SlotConfigMatch: Any means the project's default source; a local node needs the static file fallback; regions and sizes are not compared")
{
    auto slot = Slot(GameImageMediaType::BoxFront, ImageSource::Any);
    CHECK_FALSE(SlotConfigMatch::Check(*slot, ImageSource::LaunchBoxOnly, GameImageMediaType::BoxFront, MediaSource::ScreenScraper).fits);
    CHECK(SlotConfigMatch::Check(*slot, ImageSource::LaunchBoxOnly, GameImageMediaType::BoxFront, MediaSource::LaunchBox).fits);
    CHECK(SlotConfigMatch::Check(*slot, ImageSource::Any, GameImageMediaType::BoxFront, MediaSource::ScreenScraper).fits);

    // A region override and a wished size change nothing.
    slot->SetRegionOverride(RegionEnum::Japan);
    slot->SetPreferredDimensions(Vector2{600.0f, 0.0f});
    CHECK(SlotConfigMatch::Check(*slot, ImageSource::Any, GameImageMediaType::BoxFront, MediaSource::LaunchBox).fits);

    // Local: only where the chain has the static file fallback that produced it.
    const SlotConfigMatch::Result noStatic = SlotConfigMatch::Check(*slot, ImageSource::Any, GameImageMediaType::BoxFront, MediaSource::Local);
    CHECK_FALSE(noStatic.fits);
    CHECK(noStatic.reason == "source Local no longer allowed");
    Make<StaticFileFallback>(*slot, "Placeholder");
    CHECK(SlotConfigMatch::Check(*slot, ImageSource::Any, GameImageMediaType::BoxFront, MediaSource::Local).fits);
}

TEST_CASE("SlotConfigMatch: a video or manual from ScreenScraper fits a slot whose Source says LaunchBox")
{
    for (const GameImageMediaType type : {GameImageMediaType::Video, GameImageMediaType::VideoNormalized, GameImageMediaType::Manual})
    {
        auto slot = Slot(type, ImageSource::LaunchBoxOnly);
        CHECK(SlotConfigMatch::Check(*slot, ImageSource::Any, type, MediaSource::ScreenScraper).fits);
    }
    // A picture slot keeps its meaning.
    auto picture = Slot(GameImageMediaType::ClearLogo, ImageSource::LaunchBoxOnly);
    CHECK_FALSE(SlotConfigMatch::Check(*picture, ImageSource::Any, GameImageMediaType::ClearLogo, MediaSource::ScreenScraper).fits);
}
