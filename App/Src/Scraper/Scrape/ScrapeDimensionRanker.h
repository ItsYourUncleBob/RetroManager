#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Data/RetroEnums.h"

namespace RetroManager
{

// One image a dimension search knows the size of (from a peek, or from a cache record).
struct ScrapeDimensionCandidate
{
    MediaSource source = MediaSource::LaunchBox;
    // The raw region text of the source: LaunchBox's <Region> text, ScreenScraper's code ("us"), either may be empty.
    std::string region;
    // 0 when the size could not be found out.
    int width = 0;
    int height = 0;
};

// What the search wants.
struct ScrapeDimensionWish
{
    // 0 on an axis: that axis is ignored (Density and PreferSmallest only).
    int preferredWidth = 0;
    int preferredHeight = 0;
    double tolerance = 1.5;
    DimensionMatch mode = DimensionMatch::Density;
    std::vector<RegionEnum> regionPriority;
    ImageSource sourcePreference = ImageSource::Any;
};

// Ranks the candidates of a dimension search, best first (a faithful port of the old RankDimensionCandidates; the comments of the old code
// are the specification and are kept here).
//
// Two stages. 1. The outlier gate: a candidate is "in-band" when its size is acceptable; what that means depends on the mode. In-band
// candidates always rank ahead of out-of-band ones; out-of-band ones are never dropped (a graceful fallback), only demoted, and are ranked
// among themselves by the same keys. 2. Within each pool the tie-break order depends on the mode:
//   Density      in-band iff, on every axis where the preferred size is non-zero, the ratio of the candidate to it lies within the tolerance in
//                either direction. In-band: region priority, then source priority, then closeness. Out-of-band: closeness first, region and
//                source only as the last tie-break (otherwise whatever is closest wins).
//   AspectRatio  always uses both axes (an aspect ratio means nothing with one axis ignored). Aspect closeness, then area closeness, then
//                region, then source; but region and source are reached as soon as the aspect AND area deltas are within a near-tie band
//                (5 % buckets), not only when they are equal. For full-bleed 16:9 backgrounds.
//   PreferSmallest  ignores the magnitude of the preferred size, only which axes are non-zero. The reference of an axis is the smallest
//                value of that axis in the pool; in-band iff a candidate is at most `tolerance` times that minimum on every tested axis (no
//                lower bound). In-band: region, source, then ascending size. Out-of-band: ascending size first, region and source last.
// A candidate whose size is unknown always ranks last, in every mode. A tolerance below 1 is taken as 1.5. No instances.
class ScrapeDimensionRanker
{
public:
    ScrapeDimensionRanker() = delete;

    // The order of the candidates as indices into `candidates` (a stable sort: equal candidates keep their order). Empty in, empty out.
    [[nodiscard]] static std::vector<std::size_t> Rank(const std::vector<ScrapeDimensionCandidate>& candidates, const ScrapeDimensionWish& wish);

    // How far down the region priority the candidate's region is (0 best); the length of the list when it matches none.
    [[nodiscard]] static int RegionRank(const ScrapeDimensionCandidate& candidate, const std::vector<RegionEnum>& priority);
};

} // namespace RetroManager
