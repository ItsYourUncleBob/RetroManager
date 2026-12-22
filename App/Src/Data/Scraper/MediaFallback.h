#pragma once

#include "Data/RetroEnums.h"
#include "Data/Scraper/ScraperMediaConfig.h"

namespace RetroManager
{

// The properties every media candidate shares: where it may come from, which region, and how to choose among candidates by size.
class MediaFallback : public ScraperMediaConfig
{
    GD_CLASS_ABSTRACT(MediaFallback, ScraperMediaConfig)

    GD_PROPERTY(ImageSource, Source, ImageSource::Any)
    GD_ATTR_GROUP(Source, "Candidate")
    GD_ATTR_TOOLTIP(Source, "Which source this candidate may come from")
    GD_PROPERTY(RegionEnum, RegionOverride, RegionEnum::Any)
    GD_ATTR_GROUP(RegionOverride, "Candidate")
    GD_ATTR_TOOLTIP(RegionOverride, "Overrides the global RegionPriority for this candidate. Leave as Any to inherit the global list.")
    GD_PROPERTY(Vector2, PreferredDimensions, Vector2())
    GD_ATTR_GROUP(PreferredDimensions, "Size")
    GD_ATTR_TOOLTIP(PreferredDimensions, "Target/reference size for dimension search. A component of 0 means 'ignore this axis entirely' (Density/PreferSmallest only -- AspectRatio always needs both axes): e.g. (600, 0) for a clear logo with a fixed ~600px width and a free-floating height. For PreferSmallest, only WHICH component is non-zero matters (selecting which axis to rank on) -- the actual number is unused, since that mode's reference comes from the smallest candidate seen this run, not from this value.")
    GD_PROPERTY(double, DimensionTolerance, 1.5)
    GD_ATTR_GROUP(DimensionTolerance, "Size")
    GD_ATTR_TOOLTIP(DimensionTolerance, "Scale tolerance used by dimension search. Density/AspectRatio: a candidate is an outlier if its width or height individually differs from PreferredDimensions by more than this ratio in either direction (1.5 = up to 50% larger or smaller on either tested axis). PreferSmallest: a candidate is an oversized outlier if its size is more than this ratio ABOVE the smallest candidate seen this run (1.5 = up to 50% larger than the smallest is still treated as near-smallest; there is no lower bound, since the smallest candidate defines the reference point).")
    GD_PROPERTY(DimensionMatch, DimensionMatchMode, DimensionMatch::Density)
    GD_ATTR_GROUP(DimensionMatchMode, "Size")
    GD_ATTR_TOOLTIP(DimensionMatchMode, "Density: reject outliers vs a fixed PreferredDimensions target on each non-zero axis, then choose by Region/Source among what's left; closeness decides instead of Region/Source among candidates where no tested axis is close enough. AspectRatio: same outlier rejection (always both axes), but choose by closest match to PreferredDimensions' shape/size first, Region/Source only as a final tiebreak (use for fan art/backgrounds -- media that fills the whole 16:9 screen). PreferSmallest: ignores PreferredDimensions' magnitude -- ranks on whichever axis is non-zero, reference is whichever candidate is smallest on that axis THIS run, Region/Source decides among the near-smallest cluster (use for clear logos/wheel art and screenshots -- media whose one meaningful dimension has no fixed external target).")

public:
    MediaFallback();
    ~MediaFallback() override;
};

} // namespace RetroManager
