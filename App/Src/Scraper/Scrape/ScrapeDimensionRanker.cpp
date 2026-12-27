#include "Scraper/Scrape/ScrapeDimensionRanker.h"

#include <algorithm>
#include <cmath>

#include "Scraper/LaunchBox/LaunchBoxRegions.h"
#include "Scraper/Scrape/ScrapeSourceOrder.h"
#include "Scraper/ScreenScraper/ScreenScraperSystemMap.h"

namespace RetroManager
{

namespace
{

bool EqualsIgnoreCase(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    return true;
}

struct Scored
{
    std::size_t index = 0;
    // True unless a real size was expected and is not available.
    bool sizeKnown = true;
    bool inBand = false;
    // Density and PreferSmallest: how far from the ideal (1.0 perfect, smaller is better).
    double closeness = 0.0;
    // AspectRatio: |candidate aspect - preferred aspect| and |candidate area - preferred area| / preferred area.
    double aspectDelta = 0.0;
    double areaDelta = 0.0;
    int regionRank = 0;
    int sourceRank = 0;
};

// Near-tie bucket of the AspectRatio mode. A bucket (floor(delta / band)) and not a pairwise "within the band" test: that test is not
// transitive and would break the strict weak ordering the sort needs.
constexpr double AspectNearTieBand = 0.05;
constexpr double AreaNearTieBand = 0.05;

long long BucketOf(double delta, double band)
{
    return static_cast<long long>(std::floor(delta / band));
}

} // namespace

int ScrapeDimensionRanker::RegionRank(const ScrapeDimensionCandidate& candidate, const std::vector<RegionEnum>& priority)
{
    for (std::size_t i = 0; i < priority.size(); ++i)
    {
        bool matches = false;
        if (candidate.source == MediaSource::LaunchBox)
            matches = LaunchBoxRegions::Matches(priority[i], candidate.region);
        else
        {
            const std::string_view wanted = ScreenScraperSystemMap::RegionCode(priority[i]);
            matches = wanted.empty() ? candidate.region.empty() : EqualsIgnoreCase(candidate.region, wanted);
        }
        if (matches)
            return static_cast<int>(i);
    }
    return static_cast<int>(priority.size());
}

std::vector<std::size_t> ScrapeDimensionRanker::Rank(const std::vector<ScrapeDimensionCandidate>& candidates, const ScrapeDimensionWish& wish)
{
    std::vector<std::size_t> result;
    if (candidates.empty())
        return result;

    const std::vector<MediaSource> sourceOrder = ScrapeSourceOrder::For(wish.sourcePreference);
    const auto sourceRankOf = [&sourceOrder](MediaSource source) {
        const auto found = std::find(sourceOrder.begin(), sourceOrder.end(), source);
        return static_cast<int>(found - sourceOrder.begin());
    };
    const double tolerance = wish.tolerance >= 1.0 ? wish.tolerance : 1.5;

    std::vector<Scored> scored;
    scored.reserve(candidates.size());

    if (wish.mode == DimensionMatch::AspectRatio)
    {
        const int pw = wish.preferredWidth;
        const int ph = wish.preferredHeight;
        const bool havePreferred = pw > 0 && ph > 0;
        const double preferredAspect = havePreferred ? static_cast<double>(pw) / ph : 0.0;
        const double preferredArea = havePreferred ? static_cast<double>(pw) * ph : 0.0;
        for (std::size_t i = 0; i < candidates.size(); ++i)
        {
            const ScrapeDimensionCandidate& c = candidates[i];
            const bool realSizeKnown = c.width > 0 && c.height > 0;
            Scored s;
            s.index = i;
            s.sizeKnown = !havePreferred || realSizeKnown;
            s.inBand = !havePreferred;
            if (havePreferred && realSizeKnown)
            {
                const double wRatio = static_cast<double>(c.width) / pw;
                const double hRatio = static_cast<double>(c.height) / ph;
                s.inBand = wRatio >= 1.0 / tolerance && wRatio <= tolerance && hRatio >= 1.0 / tolerance && hRatio <= tolerance;
                s.aspectDelta = std::fabs(static_cast<double>(c.width) / c.height - preferredAspect);
                s.areaDelta = std::fabs(static_cast<double>(c.width) * c.height - preferredArea) / preferredArea;
            }
            s.regionRank = RegionRank(c, wish.regionPriority);
            s.sourceRank = sourceRankOf(c.source);
            scored.push_back(s);
        }
    }
    else
    {
        // Density and PreferSmallest: a preferred component of 0 ignores that axis. Density measures against the preferred value of a tested
        // axis; PreferSmallest against the smallest value of that axis in the pool (the minimum defines ratio 1.0).
        const bool preferSmallest = wish.mode == DimensionMatch::PreferSmallest;
        const bool testWidth = wish.preferredWidth != 0;
        const bool testHeight = wish.preferredHeight != 0;
        int poolMinWidth = 0;
        int poolMinHeight = 0;
        if (preferSmallest)
        {
            for (const ScrapeDimensionCandidate& c : candidates)
            {
                if (c.width <= 0 || c.height <= 0)
                    continue;
                if (testWidth && (poolMinWidth == 0 || c.width < poolMinWidth))
                    poolMinWidth = c.width;
                if (testHeight && (poolMinHeight == 0 || c.height < poolMinHeight))
                    poolMinHeight = c.height;
            }
        }
        const int refWidth = preferSmallest ? poolMinWidth : wish.preferredWidth;
        const int refHeight = preferSmallest ? poolMinHeight : wish.preferredHeight;
        const bool haveReference = (testWidth && refWidth > 0) || (testHeight && refHeight > 0);
        for (std::size_t i = 0; i < candidates.size(); ++i)
        {
            const ScrapeDimensionCandidate& c = candidates[i];
            const bool realSizeKnown = c.width > 0 && c.height > 0;
            Scored s;
            s.index = i;
            // Without any reference dimension quality is moot: nobody is demoted for it.
            s.sizeKnown = !haveReference || realSizeKnown;
            s.inBand = !haveReference;
            if (haveReference && realSizeKnown)
            {
                bool passWidth = true;
                bool passHeight = true;
                double worst = 1.0;
                if (testWidth && refWidth > 0)
                {
                    const double ratio = static_cast<double>(c.width) / refWidth;
                    passWidth = preferSmallest ? ratio <= tolerance : (ratio >= 1.0 / tolerance && ratio <= tolerance);
                    worst = std::max({worst, ratio, 1.0 / ratio});
                }
                if (testHeight && refHeight > 0)
                {
                    const double ratio = static_cast<double>(c.height) / refHeight;
                    passHeight = preferSmallest ? ratio <= tolerance : (ratio >= 1.0 / tolerance && ratio <= tolerance);
                    worst = std::max({worst, ratio, 1.0 / ratio});
                }
                s.inBand = passWidth && passHeight;
                s.closeness = worst;
            }
            s.regionRank = RegionRank(c, wish.regionPriority);
            s.sourceRank = sourceRankOf(c.source);
            scored.push_back(s);
        }
    }

    const bool aspectMode = wish.mode == DimensionMatch::AspectRatio;
    std::stable_sort(scored.begin(), scored.end(), [aspectMode](const Scored& a, const Scored& b) {
        // Unknown sizes last, in every mode.
        if (a.sizeKnown != b.sizeKnown)
            return a.sizeKnown;
        // In-band before out-of-band (equal when both sizes are unknown: the flag is then moot).
        if (a.sizeKnown && a.inBand != b.inBand)
            return a.inBand;
        if (aspectMode)
        {
            const long long aspectA = BucketOf(a.aspectDelta, AspectNearTieBand);
            const long long aspectB = BucketOf(b.aspectDelta, AspectNearTieBand);
            if (aspectA != aspectB)
                return aspectA < aspectB;
            const long long areaA = BucketOf(a.areaDelta, AreaNearTieBand);
            const long long areaB = BucketOf(b.areaDelta, AreaNearTieBand);
            if (areaA != areaB)
                return areaA < areaB;
            if (a.regionRank != b.regionRank)
                return a.regionRank < b.regionRank;
            if (a.sourceRank != b.sourceRank)
                return a.sourceRank < b.sourceRank;
            // Same buckets, region and source: strict closeness keeps the order deterministic.
            if (std::fabs(a.aspectDelta - b.aspectDelta) > 1e-9)
                return a.aspectDelta < b.aspectDelta;
            return a.areaDelta < b.areaDelta;
        }
        if (a.inBand)
        {
            if (a.regionRank != b.regionRank)
                return a.regionRank < b.regionRank;
            if (a.sourceRank != b.sourceRank)
                return a.sourceRank < b.sourceRank;
            return a.closeness < b.closeness;
        }
        if (std::fabs(a.closeness - b.closeness) > 1e-9)
            return a.closeness < b.closeness;
        if (a.regionRank != b.regionRank)
            return a.regionRank < b.regionRank;
        return a.sourceRank < b.sourceRank;
    });

    result.reserve(scored.size());
    for (const Scored& s : scored)
        result.push_back(s.index);
    return result;
}

} // namespace RetroManager
