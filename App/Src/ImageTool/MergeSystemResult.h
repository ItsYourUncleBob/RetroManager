#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ImageTool/MergePlanRow.h"

namespace RetroManager
{

// What merge-plan found for one system (MergeSystemPlanner).
struct MergeSystemResult
{
    std::vector<MergePlanRow> rows;
    // Rows per MergeAction, and the bytes of the rows that say add.
    std::array<std::size_t, 5> counts{};
    std::uint64_t addBytes = 0;
    // Entries of the image's game list whose file is not there.
    std::size_t listedMissing = 0;
    // Games that could not be read.
    std::size_t failures = 0;
    std::vector<std::string> warnings;
    bool cancelled = false;
};

} // namespace RetroManager
