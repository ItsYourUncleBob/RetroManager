// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "Scraper/Scrape/ScrapeDimensionRanker.h"
#include "Scraper/Scrape/ScrapeSourceOrder.h"

using namespace RetroManager;

namespace
{

ScrapeDimensionCandidate Lb(const std::string& region, int w, int h)
{
    return {MediaSource::LaunchBox, region, w, h};
}

ScrapeDimensionCandidate Ss(const std::string& region, int w, int h)
{
    return {MediaSource::ScreenScraper, region, w, h};
}

ScrapeDimensionWish Wish(DimensionMatch mode, int w, int h, double tolerance = 1.5)
{
    ScrapeDimensionWish wish;
    wish.mode = mode;
    wish.preferredWidth = w;
    wish.preferredHeight = h;
    wish.tolerance = tolerance;
    wish.regionPriority = {RegionEnum::NorthAmerica, RegionEnum::Europe, RegionEnum::World};
    wish.sourcePreference = ImageSource::LaunchBoxFirst;
    return wish;
}

using Order = std::vector<std::size_t>;

} // namespace

TEST_CASE("Source order of every ImageSource, and the sources of a dimension search")
{
    using V = std::vector<MediaSource>;
    CHECK(ScrapeSourceOrder::For(ImageSource::ScreenScraperOnly) == V{MediaSource::ScreenScraper});
    CHECK(ScrapeSourceOrder::For(ImageSource::LaunchBoxOnly) == V{MediaSource::LaunchBox});
    CHECK(ScrapeSourceOrder::For(ImageSource::ScreenScraperFirst) == V{MediaSource::ScreenScraper, MediaSource::LaunchBox});
    CHECK(ScrapeSourceOrder::For(ImageSource::LaunchBoxFirst) == V{MediaSource::LaunchBox, MediaSource::ScreenScraper});
    CHECK(ScrapeSourceOrder::For(ImageSource::Any) == V{MediaSource::LaunchBox, MediaSource::ScreenScraper});
    CHECK(ScrapeSourceOrder::For(ImageSource::PixelcadeOnly).empty());
    CHECK(ScrapeSourceOrder::IsUnsupported(ImageSource::PixelcadeOnly));
    CHECK(ScrapeSourceOrder::ForDimensionSearch(ImageSource::ScreenScraperOnly) == V{MediaSource::ScreenScraper});
    CHECK(ScrapeSourceOrder::ForDimensionSearch(ImageSource::LaunchBoxOnly) == V{MediaSource::LaunchBox});
    CHECK(ScrapeSourceOrder::ForDimensionSearch(ImageSource::ScreenScraperFirst) == V{MediaSource::LaunchBox, MediaSource::ScreenScraper});
    CHECK(ScrapeSourceOrder::ForDimensionSearch(ImageSource::LaunchBoxFirst) == V{MediaSource::LaunchBox, MediaSource::ScreenScraper});
    CHECK(ScrapeSourceOrder::ForDimensionSearch(ImageSource::PixelcadeOnly).empty());
}

TEST_CASE("Ranker: empty input gives empty output, a single candidate ranks first")
{
    CHECK(ScrapeDimensionRanker::Rank({}, Wish(DimensionMatch::Density, 600, 0)).empty());
    CHECK(ScrapeDimensionRanker::Rank({Lb("", 100, 100)}, Wish(DimensionMatch::Density, 600, 0)) == Order{0});
}

TEST_CASE("Ranker Density: in-band candidates by region, then source, then closeness")
{
    // 600 x 0: only the width is tested; 1.5 tolerance = 400..900.
    const std::vector<ScrapeDimensionCandidate> candidates = {
        Lb("Europe", 610, 300),        // 0 in band, Europe
        Lb("North America", 880, 100), // 1 in band, North America (best region), far from ideal
        Ss("us", 590, 100),            // 2 in band, North America, closer, but ScreenScraper
        Lb("North America", 2000, 900),// 3 out of band
        Lb("Japan", 600, 10),          // 4 in band, no priority region
    };
    CHECK(ScrapeDimensionRanker::Rank(candidates, Wish(DimensionMatch::Density, 600, 0)) == Order{1, 2, 0, 4, 3});
}

TEST_CASE("Ranker Density: out-of-band candidates are ordered by closeness first")
{
    // Nothing is within the band: the closest wins even though the region of the other is preferred.
    const std::vector<ScrapeDimensionCandidate> candidates = {
        Lb("North America", 3000, 100), // 0 ratio 5
        Lb("Japan", 1500, 100),         // 1 ratio 2.5
        Ss("eu", 200, 100),             // 2 ratio 3 (1/3)
    };
    CHECK(ScrapeDimensionRanker::Rank(candidates, Wish(DimensionMatch::Density, 600, 0)) == Order{1, 2, 0});
}

TEST_CASE("Ranker Density: both axes are tested, a zero component is ignored, an unknown size comes last")
{
    const std::vector<ScrapeDimensionCandidate> candidates = {
        Lb("North America", 0, 0),      // 0 unknown
        Lb("North America", 600, 2000), // 1 width fine, height far off
        Lb("Europe", 620, 410),         // 2 both fine
    };
    CHECK(ScrapeDimensionRanker::Rank(candidates, Wish(DimensionMatch::Density, 600, 400)) == Order{2, 1, 0});
    // Height ignored: candidate 1 is now in band and has the better region.
    CHECK(ScrapeDimensionRanker::Rank(candidates, Wish(DimensionMatch::Density, 600, 0)) == Order{1, 2, 0});
}

TEST_CASE("Ranker Density: the tolerance is symmetric and a tolerance below 1 is taken as 1.5")
{
    const std::vector<ScrapeDimensionCandidate> candidates = {
        Lb("Japan", 400, 10),           // 0 ratio 0.667 = exactly 1/1.5: in band
        Lb("North America", 399, 10),   // 1 just under: out of band
        Lb("Europe", 900, 10),          // 2 ratio 1.5: in band
        Lb("North America", 901, 10),   // 3 just over: out of band
    };
    // In band: Europe (region 1) before Japan (no region); out of band by closeness: 399 (1.5038) before 901 (1.5017)? 901 is closer.
    CHECK(ScrapeDimensionRanker::Rank(candidates, Wish(DimensionMatch::Density, 600, 0)) == Order{2, 0, 3, 1});
    CHECK(ScrapeDimensionRanker::Rank(candidates, Wish(DimensionMatch::Density, 600, 0, 0.2)) == Order{2, 0, 3, 1});
}

TEST_CASE("Ranker PreferSmallest: the reference is the smallest of the pool, region decides among the near-smallest")
{
    // Width only; smallest is 300, so up to 450 is near-smallest.
    const std::vector<ScrapeDimensionCandidate> candidates = {
        Lb("North America", 440, 50),  // 0 near-smallest, best region
        Lb("Europe", 300, 50),         // 1 the smallest
        Ss("us", 449, 50),             // 2 near-smallest, North America, ScreenScraper
        Lb("North America", 800, 50),  // 3 oversized
        Lb("Japan", 460, 50),          // 4 oversized (just)
    };
    // In band by region then source: 0 (NA, LB), 2 (NA, SS), 1 (Europe); out of band by size: 4 (460), 3 (800).
    CHECK(ScrapeDimensionRanker::Rank(candidates, Wish(DimensionMatch::PreferSmallest, 600, 0)) == Order{0, 2, 1, 4, 3});
}

TEST_CASE("Ranker PreferSmallest: only which axis is non-zero matters, not its number")
{
    const std::vector<ScrapeDimensionCandidate> candidates = {
        Lb("Europe", 100, 900),
        Lb("North America", 5000, 300),
    };
    // Height tested: 300 is the minimum, 900 is 3 times it: out of band; so candidate 1 first.
    CHECK(ScrapeDimensionRanker::Rank(candidates, Wish(DimensionMatch::PreferSmallest, 0, 1)) == Order{1, 0});
    CHECK(ScrapeDimensionRanker::Rank(candidates, Wish(DimensionMatch::PreferSmallest, 0, 99999)) == Order{1, 0});
    // Width tested: 100 is the minimum, 5000 is far above it.
    CHECK(ScrapeDimensionRanker::Rank(candidates, Wish(DimensionMatch::PreferSmallest, 7, 0)) == Order{0, 1});
}

TEST_CASE("Ranker PreferSmallest: an unknown size does not define the reference and ranks last")
{
    const std::vector<ScrapeDimensionCandidate> candidates = {
        Lb("North America", 0, 0),
        Lb("Europe", 500, 100),
    };
    CHECK(ScrapeDimensionRanker::Rank(candidates, Wish(DimensionMatch::PreferSmallest, 600, 0)) == Order{1, 0});
}

TEST_CASE("Ranker AspectRatio: shape and size first, region only within the near-tie bucket")
{
    // 1920 x 1080 wanted (aspect 1.778). 0: a 4:3 image; 1 and 2: both 16:9 of a similar size (same bucket), the better region wins;
    // 3: 16:9 but tiny (out of band).
    const std::vector<ScrapeDimensionCandidate> candidates = {
        Lb("North America", 1600, 1200), // 0 aspect 1.333 (delta 0.44)
        Lb("Europe", 1920, 1080),        // 1 perfect
        Lb("North America", 1900, 1070), // 2 same bucket as 1 (deltas under 5 %), better region
        Lb("North America", 320, 180),   // 3 right shape, far too small
    };
    CHECK(ScrapeDimensionRanker::Rank(candidates, Wish(DimensionMatch::AspectRatio, 1920, 1080)) == Order{2, 1, 0, 3});
}

TEST_CASE("Ranker AspectRatio always uses both axes: a zero component means no preference")
{
    const std::vector<ScrapeDimensionCandidate> candidates = {
        Lb("Europe", 10, 10),
        Lb("North America", 5000, 20),
    };
    // No usable preferred size: nothing is demoted, region and source decide.
    CHECK(ScrapeDimensionRanker::Rank(candidates, Wish(DimensionMatch::AspectRatio, 1920, 0)) == Order{1, 0});
}

TEST_CASE("Ranker keeps the order of equal candidates (a stable sort) and an unknown size ranks last in every mode")
{
    for (const DimensionMatch mode : {DimensionMatch::Density, DimensionMatch::AspectRatio, DimensionMatch::PreferSmallest})
    {
        const std::vector<ScrapeDimensionCandidate> candidates = {
            Lb("Japan", 0, 0),
            Lb("Japan", 600, 400),
            Lb("Japan", 600, 400),
        };
        const Order order = ScrapeDimensionRanker::Rank(candidates, Wish(mode, 600, 400));
        CHECK(order == Order{1, 2, 0});
    }
}

TEST_CASE("Ranker region rank: LaunchBox texts and ScreenScraper codes")
{
    const std::vector<RegionEnum> priority = {RegionEnum::Europe, RegionEnum::World};
    CHECK(ScrapeDimensionRanker::RegionRank(Lb("Europe", 1, 1), priority) == 0);
    CHECK(ScrapeDimensionRanker::RegionRank(Lb("World", 1, 1), priority) == 1);
    CHECK(ScrapeDimensionRanker::RegionRank(Lb("", 1, 1), priority) == 1);
    CHECK(ScrapeDimensionRanker::RegionRank(Lb("Japan", 1, 1), priority) == 2);
    CHECK(ScrapeDimensionRanker::RegionRank(Ss("eu", 1, 1), priority) == 0);
    CHECK(ScrapeDimensionRanker::RegionRank(Ss("EU", 1, 1), priority) == 0);
    CHECK(ScrapeDimensionRanker::RegionRank(Ss("wor", 1, 1), priority) == 1);
    CHECK(ScrapeDimensionRanker::RegionRank(Ss("jp", 1, 1), priority) == 2);
    CHECK(ScrapeDimensionRanker::RegionRank(Ss("us", 1, 1), {}) == 0);
}
