#include "Import/Legacy/LegacyMediaConverter.h"

#include "Data/Mix/MixGameMediaSource.h"
#include "Data/Mix/MixSystemMediaSource.h"
#include "Data/Scraper/GameMediaSourceConfig.h"
#include "Data/Scraper/MediaFallback.h"
#include "Data/Scraper/ScraperGameMediaConfig.h"
#include "Data/Scraper/ScraperGameMediaFallback.h"
#include "Data/Scraper/ScraperSystemMediaConfig.h"
#include "Data/Scraper/ScraperSystemMediaFallback.h"
#include "Data/Scraper/StaticFileFallback.h"
#include "Data/Scraper/SystemMediaSourceConfig.h"
#include "Import/Legacy/LegacyEnums.h"
#include "Import/Legacy/LegacySchema.h"
#include "Import/Legacy/LegacyTree.h"
#include "Import/Legacy/LegacyValues.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

void ApplyFallback(MediaFallback& target, const LegacyObject& old)
{
    if (const auto value = LegacyEnums::Parse("ImageSource", old.Find("Source")))
        target.SetSource(static_cast<ImageSource>(*value));
    if (const auto value = LegacyEnums::Parse("RegionEnum", old.Find("RegionOverride")))
        target.SetRegionOverride(static_cast<RegionEnum>(*value));
    if (const auto value = LegacyValues::Point(old.Find("PreferredDimensions")))
        target.SetPreferredDimensions(*value);
    target.SetDimensionTolerance(LegacyValues::Double(old.Find("DimensionTolerance"), 1.5));
    if (const auto value = LegacyEnums::Parse("DimensionMatch", old.Find("DimensionMatchMode")))
        target.SetDimensionMatchMode(static_cast<DimensionMatch>(*value));
}

void ApplyGameType(GameMediaSourceConfig& target, const LegacyObject& old)
{
    if (const auto value = LegacyEnums::Parse("GameImageMediaType", old.Find("MediaType")))
        target.SetMediaType(static_cast<GameImageMediaType>(*value));
    ApplyFallback(target, old);
}

void ApplySystemType(SystemMediaSourceConfig& target, const LegacyObject& old)
{
    if (const auto value = LegacyEnums::Parse("SystemImageMediaType", old.Find("MediaType")))
        target.SetMediaType(static_cast<SystemImageMediaType>(*value));
    ApplyFallback(target, old);
}

} // namespace

void LegacyMediaConverter::SkipTree(LegacyContext& context, const LegacyObject& old, const std::string& reason)
{
    context.report.Skipped(old.type, reason, old.name);
    for (const LegacyObject& child : old.children)
        SkipTree(context, child, "below a skipped " + old.type);
}

GDItem* LegacyMediaConverter::Convert(LegacyContext& context, const LegacyObject& old, GDItem& parent)
{
    LegacyReport& report = context.report;
    if (const std::string_view reason = LegacySchema::SkippedClassReason(old.type); !reason.empty())
    {
        SkipTree(context, old, std::string(reason));
        return nullptr;
    }
    GDItem* made = nullptr;
    if (old.type == "RetroScraperGameMediaConfig")
    {
        auto* slot = LegacyTree::Make<ScraperGameMediaConfig>(parent, old.name, "Slot", report, old.type);
        if (slot == nullptr)
            return nullptr;
        ApplyGameType(*slot, old);
        slot->SetOutputTag(LegacyValues::Text(old.Find("OutputTag")));
        if (const auto value = LegacyEnums::Parse("MediaPriority", old.Find("Priority")))
            slot->SetPriority(static_cast<MediaPriority>(*value));
        made = slot;
    }
    else if (old.type == "MixGameMediaSource")
    {
        auto* source = LegacyTree::Make<MixGameMediaSource>(parent, old.name, "Game Source", report, old.type);
        if (source == nullptr)
            return nullptr;
        ApplyGameType(*source, old);
        made = source;
    }
    else if (old.type == "GameMediaFallback")
    {
        auto* fallback = LegacyTree::Make<ScraperGameMediaFallback>(parent, old.name, "Fallback", report, old.type);
        if (fallback == nullptr)
            return nullptr;
        ApplyGameType(*fallback, old);
        made = fallback;
    }
    else if (old.type == "RetroScraperSystemMediaConfig")
    {
        auto* slot = LegacyTree::Make<ScraperSystemMediaConfig>(parent, old.name, "System Slot", report, old.type);
        if (slot == nullptr)
            return nullptr;
        ApplySystemType(*slot, old);
        made = slot;
    }
    else if (old.type == "MixSystemMediaSource")
    {
        auto* source = LegacyTree::Make<MixSystemMediaSource>(parent, old.name, "System Source", report, old.type);
        if (source == nullptr)
            return nullptr;
        ApplySystemType(*source, old);
        made = source;
    }
    else if (old.type == "SystemMediaFallback")
    {
        auto* fallback = LegacyTree::Make<ScraperSystemMediaFallback>(parent, old.name, "System Fallback", report, old.type);
        if (fallback == nullptr)
            return nullptr;
        ApplySystemType(*fallback, old);
        made = fallback;
    }
    else if (old.type == "StaticFileFallback")
    {
        auto* fallback = LegacyTree::Make<StaticFileFallback>(parent, old.name, "Static File", report, old.type);
        if (fallback == nullptr)
            return nullptr;
        ApplyFallback(*fallback, old);
        fallback->SetMediaFile(LegacyValues::Text(old.Find("MediaFile")));
        made = fallback;
    }
    else
    {
        SkipTree(context, old, "the new project has no place for it here");
        return nullptr;
    }
    report.Converted(old.type);
    if (old.id != 0)
        context.configIds[old.id] = made->Id();
    for (const LegacyObject& child : old.children)
        (void)Convert(context, child, *made);
    return made;
}

} // namespace RetroManager
