#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Data/RetroEnums.h"

namespace RetroManager
{

// What the parenthesised tags of a No-Intro style name say ("Game Name (USA, Europe) (Rev 1) (Beta)"). Used to choose between the ROMs
// of one title when a list entry matches several.
struct TitleTagInfo
{
    // The regions named by the tags, in the order they were written (Any is never in it).
    std::vector<RegionEnum> regions;
    // A "Beta", "Proto", "Demo", "Sample", "Preview" or "Alpha" tag.
    bool preRelease = false;
};

class TitleTags
{
public:
    TitleTags() = delete;

    // Reads the tags of a name; text outside parentheses and brackets is not looked at.
    [[nodiscard]] static TitleTagInfo Parse(std::string_view name);
    // The regions a game's Region property names ("us", "eu", "jp", "wor", also written out), as a comma separated list.
    [[nodiscard]] static std::vector<RegionEnum> ParseRegionCodes(std::string_view codes);
    // The position of the best of `regions` in `priority` (0 is best); priority.size() when none is listed or `regions` is empty.
    [[nodiscard]] static std::size_t RegionRank(const std::vector<RegionEnum>& regions, const std::vector<RegionEnum>& priority);
};

} // namespace RetroManager
