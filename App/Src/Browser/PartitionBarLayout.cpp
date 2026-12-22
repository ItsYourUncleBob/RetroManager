#include "Browser/PartitionBarLayout.h"

#include <algorithm>

namespace RetroManager
{

std::vector<PartitionSegment> PartitionBarLayout::Compute(const std::vector<GptPartition>& partitions, float totalWidth, float minimumWidth, float gap)
{
    std::vector<PartitionSegment> segments;
    const std::size_t count = partitions.size();
    if (count == 0 || totalWidth <= 0.0f)
        return segments;
    const float gaps = gap * static_cast<float>(count - 1);
    const float room = std::max(0.0f, totalWidth - gaps);

    // Proportional widths; a segment that comes out narrower than the minimum is fixed at the minimum and the rest share what is left.
    std::vector<double> lengths(count);
    for (std::size_t i = 0; i < count; ++i)
        lengths[i] = static_cast<double>(std::max<std::uint64_t>(partitions[i].ByteLength(), 1));
    std::vector<bool> fixed(count, false);
    std::vector<float> widths(count, minimumWidth);
    for (std::size_t round = 0; round <= count; ++round)
    {
        double freeLength = 0.0;
        std::size_t fixedCount = 0;
        for (std::size_t i = 0; i < count; ++i)
        {
            if (fixed[i])
                ++fixedCount;
            else
                freeLength += lengths[i];
        }
        const float freeRoom = std::max(0.0f, room - minimumWidth * static_cast<float>(fixedCount));
        bool changed = false;
        for (std::size_t i = 0; i < count; ++i)
        {
            if (fixed[i])
                continue;
            widths[i] = freeLength > 0.0 ? static_cast<float>(freeRoom * lengths[i] / freeLength) : 0.0f;
            if (widths[i] < minimumWidth)
            {
                fixed[i] = true;
                widths[i] = minimumWidth;
                changed = true;
            }
        }
        if (!changed)
            break;
    }

    float x = 0.0f;
    for (std::size_t i = 0; i < count; ++i)
    {
        segments.push_back(PartitionSegment{i, x, widths[i]});
        x += widths[i] + gap;
    }
    return segments;
}

} // namespace RetroManager
