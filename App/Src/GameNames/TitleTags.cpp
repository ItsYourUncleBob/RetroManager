#include "GameNames/TitleTags.h"

#include <algorithm>

#include "GameNames/TitleText.h"

namespace RetroManager
{

namespace
{

std::string_view Trim(std::string_view text)
{
    while (!text.empty() && TitleText::IsSpace(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && TitleText::IsSpace(text.back()))
        text.remove_suffix(1);
    return text;
}

// Any is returned for a word that is no region.
RegionEnum RegionOfWord(std::string_view word)
{
    const std::string lower = TitleText::Lower(word);
    if (lower == "usa" || lower == "us" || lower == "canada" || lower == "north america")
        return RegionEnum::NorthAmerica;
    if (lower == "europe" || lower == "eu" || lower == "eur" || lower == "uk" || lower == "france" || lower == "germany" || lower == "spain" || lower == "italy" ||
        lower == "netherlands" || lower == "sweden" || lower == "denmark" || lower == "norway" || lower == "finland" || lower == "australia" || lower == "scandinavia")
        return RegionEnum::Europe;
    if (lower == "japan" || lower == "jp" || lower == "jpn")
        return RegionEnum::Japan;
    if (lower == "world" || lower == "wor")
        return RegionEnum::World;
    return RegionEnum::Any;
}

bool IsPreReleaseWord(std::string_view tag)
{
    const std::string lower = TitleText::Lower(tag);
    for (const char* word : {"beta", "proto", "demo", "sample", "preview", "alpha"})
    {
        if (lower.starts_with(word))
            return true;
    }
    return false;
}

void AddRegion(std::vector<RegionEnum>& regions, RegionEnum region)
{
    if (region != RegionEnum::Any && std::ranges::find(regions, region) == regions.end())
        regions.push_back(region);
}

} // namespace

TitleTagInfo TitleTags::Parse(std::string_view name)
{
    TitleTagInfo info;
    std::size_t i = 0;
    while (i < name.size())
    {
        const char open = name[i];
        if (open != '(' && open != '[')
        {
            ++i;
            continue;
        }
        const std::size_t close = name.find(open == '(' ? ')' : ']', i + 1);
        if (close == std::string_view::npos)
            break;
        const std::string_view group = name.substr(i + 1, close - i - 1);
        i = close + 1;
        if (IsPreReleaseWord(Trim(group)))
            info.preRelease = true;
        std::size_t start = 0;
        while (start <= group.size())
        {
            std::size_t comma = group.find(',', start);
            if (comma == std::string_view::npos)
                comma = group.size();
            AddRegion(info.regions, RegionOfWord(Trim(group.substr(start, comma - start))));
            start = comma + 1;
        }
    }
    return info;
}

std::vector<RegionEnum> TitleTags::ParseRegionCodes(std::string_view codes)
{
    std::vector<RegionEnum> regions;
    std::size_t start = 0;
    while (start <= codes.size())
    {
        std::size_t end = codes.find_first_of(",;|", start);
        if (end == std::string_view::npos)
            end = codes.size();
        AddRegion(regions, RegionOfWord(Trim(codes.substr(start, end - start))));
        start = end + 1;
    }
    return regions;
}

std::size_t TitleTags::RegionRank(const std::vector<RegionEnum>& regions, const std::vector<RegionEnum>& priority)
{
    std::size_t best = priority.size();
    for (const RegionEnum region : regions)
    {
        const auto found = std::ranges::find(priority, region);
        if (found != priority.end())
            best = std::min(best, static_cast<std::size_t>(found - priority.begin()));
    }
    return best;
}

} // namespace RetroManager
