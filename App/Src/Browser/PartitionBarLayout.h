#pragma once

#include <vector>

#include "Browser/PartitionSegment.h"
#include "Sources/GptPartition.h"

namespace RetroManager
{

// Where the partitions of an image are drawn on the bar: widths in proportion to the sizes, none narrower than `minimumWidth` (the
// others give up the room), `gap` between neighbours. The segments fill `totalWidth` exactly when there is room for all minimums.
class PartitionBarLayout
{
public:
    PartitionBarLayout() = delete;

    [[nodiscard]] static std::vector<PartitionSegment> Compute(const std::vector<GptPartition>& partitions, float totalWidth, float minimumWidth, float gap);
};

} // namespace RetroManager
