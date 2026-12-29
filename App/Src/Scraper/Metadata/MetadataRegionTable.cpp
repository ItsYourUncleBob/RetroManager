#include "Scraper/Metadata/MetadataRegionTable.h"

#include <algorithm>
#include <array>
#include <utility>

#include "StringUtil.h"

namespace RetroManager
{

namespace
{

struct RegionLanguages
{
    std::string_view code;
    std::array<std::string_view, 5> languages;
};

constexpr std::array<RegionLanguages, 20> Languages = {{
    {"wor", {"en"}},
    {"ss", {"en"}},
    {"us", {"en"}},
    {"ca", {"en", "fr"}},
    {"eu", {"en", "fr", "de", "es", "it"}},
    {"uk", {"en"}},
    {"au", {"en"}},
    {"fr", {"fr"}},
    {"de", {"de"}},
    {"es", {"es"}},
    {"it", {"it"}},
    {"nl", {"nl"}},
    {"se", {"sv"}},
    {"pt", {"pt"}},
    {"br", {"pt"}},
    {"ru", {"ru"}},
    {"jp", {"ja"}},
    {"kr", {"ko"}},
    {"cn", {"zh"}},
    {"tw", {"zh"}},
}};

template <class Vector>
void AddOnce(Vector& list, const typename Vector::value_type& value)
{
    if (std::ranges::find(list, value) == list.end())
        list.push_back(value);
}

} // namespace

std::vector<std::string_view> MetadataRegionTable::CodesOf(RegionEnum region)
{
    switch (region)
    {
    case RegionEnum::World: return {"wor", "ss"};
    case RegionEnum::NorthAmerica: return {"us", "ca"};
    case RegionEnum::Europe: return {"eu", "uk", "fr", "de", "es", "it", "nl", "se", "pt", "au"};
    case RegionEnum::Japan: return {"jp"};
    case RegionEnum::Any: break;
    }
    return {};
}

std::vector<std::string_view> MetadataRegionTable::LanguagesOf(std::string_view regionCode)
{
    for (const RegionLanguages& entry : Languages)
    {
        if (entry.code == regionCode)
        {
            std::vector<std::string_view> result;
            for (const std::string_view language : entry.languages)
                if (!language.empty())
                    result.push_back(language);
            return result;
        }
    }
    return {};
}

std::vector<RegionEnum> MetadataRegionTable::EffectiveOrder(const std::vector<RegionEnum>& priority)
{
    std::vector<RegionEnum> order;
    for (const RegionEnum region : priority)
        if (region != RegionEnum::Any)
            AddOnce(order, region);
    for (const RegionEnum region : {RegionEnum::World, RegionEnum::NorthAmerica, RegionEnum::Europe, RegionEnum::Japan})
        AddOnce(order, region);
    return order;
}

std::vector<std::string> MetadataRegionTable::RegionCodes(const std::vector<RegionEnum>& priority)
{
    std::vector<std::string> codes;
    for (const RegionEnum region : EffectiveOrder(priority))
        for (const std::string_view code : CodesOf(region))
            AddOnce(codes, std::string(code));
    return codes;
}

std::vector<std::string> MetadataRegionTable::DescriptionLanguages(const std::vector<RegionEnum>& priority, const std::vector<std::string>& configured)
{
    std::vector<std::string> languages;
    for (const std::string& code : configured)
    {
        const std::string lower = GenericData::StringUtil::ToLowerAscii(code);
        if (!lower.empty())
            AddOnce(languages, lower);
    }
    if (!languages.empty())
        return languages;
    languages.push_back("en");
    for (const RegionEnum region : priority)
        for (const std::string_view code : CodesOf(region))
            for (const std::string_view language : LanguagesOf(code))
                AddOnce(languages, std::string(language));
    return languages;
}

} // namespace RetroManager
