#pragma once

#include <cstddef>

namespace RetroManager
{

// One partition on the partition bar: its index in the table's list and where it is drawn.
struct PartitionSegment
{
    std::size_t index = 0;
    float x = 0.0f;
    float width = 0.0f;
};

} // namespace RetroManager
