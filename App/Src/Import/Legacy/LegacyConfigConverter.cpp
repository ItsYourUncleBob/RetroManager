#include "Import/Legacy/LegacyConfigConverter.h"

#include <algorithm>

#include "Data/Scraper/ScraperGameConfig.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Data/Scraper/ScraperSystemConfig.h"
#include "Import/Legacy/LegacyEnums.h"
#include "Import/Legacy/LegacyMediaConverter.h"
#include "Import/Legacy/LegacyPlatforms.h"
#include "Import/Legacy/LegacySchema.h"
#include "Import/Legacy/LegacyTree.h"
#include "Import/Legacy/LegacyValues.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

void ConvertGameConfig(LegacyContext& context, const LegacyObject& old, ScraperSystemConfig& parent)
{
    auto* gameConfig = LegacyTree::Make<ScraperGameConfig>(parent, old.name, "Games", context.report, old.type);
    if (gameConfig == nullptr)
        return;
    context.report.Converted(old.type);
    for (const LegacyObject& child : old.children)
    {
        if (child.type == "RetroScraperGameMixConfig")
        {
            auto* mix = LegacyTree::Make<ScraperGameMixConfig>(*gameConfig, child.name, "Mix", context.report, child.type);
            if (mix == nullptr)
                continue;
            mix->SetOutputTag(LegacyValues::Text(child.Find("OutputTag")));
            if (const std::uint64_t mixId = LegacyValues::Id(child.Find("Mix")); mixId != 0)
                context.gameMixRefs.emplace_back(mix, mixId);
            context.report.Converted(child.type);
        }
        else
            (void)LegacyMediaConverter::Convert(context, child, *gameConfig);
    }
}

void ConvertSystemConfig(LegacyContext& context, const LegacyObject& old, ScraperConfig& parent)
{
    auto* config = LegacyTree::Make<ScraperSystemConfig>(parent, old.name, "Systems", context.report, old.type);
    if (config == nullptr)
        return;
    context.report.Converted(old.type);
    if (const std::optional<std::int64_t> category = LegacyEnums::Parse("SystemCategory", old.Find("Category")))
        config->SetCategory(static_cast<SystemCategory>(*category));
    if (const JsonValue* systems = old.Find("SpecificSystems"); systems != nullptr && systems->IsArray())
    {
        std::vector<std::string>& ids = config->SpecificSystemsMutable();
        for (const JsonValue& item : systems->Items())
        {
            const std::optional<int> number = LegacyPlatforms::Number(&item);
            const RetroSystemInfo* info = number ? context.table.FindByCacheId(*number) : nullptr;
            if (info == nullptr)
            {
                context.report.NotCarried("RetroScraperSystemConfig.SpecificSystems", "the platform is not in the system table", LegacyValues::Text(&item));
                continue;
            }
            if (std::ranges::find(ids, info->id) == ids.end())
                ids.push_back(info->id);
        }
    }
    for (const LegacyObject& child : old.children)
    {
        if (child.type == "RetroScraperGameConfig")
            ConvertGameConfig(context, child, *config);
        else
            (void)LegacyMediaConverter::Convert(context, child, *config);
    }
}

} // namespace

void LegacyConfigConverter::Convert(LegacyContext& context, const std::vector<LegacyObject>& configs)
{
    bool first = true;
    for (const LegacyObject& old : configs)
    {
        if (!first)
        {
            LegacyMediaConverter::SkipTree(context, old, "the file holds more than one configuration; the first is used");
            continue;
        }
        first = false;
        ScraperConfig& config = *context.scraperConfig;
        context.report.Converted(old.type);
        if (const JsonValue* priority = old.Find("RegionPriority"))
        {
            std::size_t unknown = 0;
            config.RegionPriorityMutable().clear();
            for (const std::int64_t region : LegacyEnums::ParseList("RegionEnum", priority, unknown))
                config.RegionPriorityMutable().push_back(static_cast<RegionEnum>(region));
            if (unknown > 0)
                context.report.NotCarried("RetroScraperConfig.RegionPriority", "not a region the new project knows", {}, unknown);
        }
        if (const auto source = LegacyEnums::Parse("ImageSource", old.Find("DefaultSource")))
            config.SetDefaultSource(static_cast<ImageSource>(*source));
        config.SetScreenScraperCacheRefreshDays(LegacyValues::Int(old.Find("ScreenScraperCacheRefreshDays"), 7));
        for (const LegacyObject& child : old.children)
        {
            if (child.type == "RetroScraperSystemConfig")
                ConvertSystemConfig(context, child, config);
            else
                LegacyMediaConverter::SkipTree(context, child, "the new project has no place for it here");
        }
    }
}

} // namespace RetroManager
