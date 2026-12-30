#include "Import/Legacy/LegacySchema.h"

#include <array>
#include <initializer_list>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "Import/ImportMediaKinds.h"

namespace RetroManager
{

namespace
{

struct ClassInfo
{
    // A property name to the reason it is skipped; an empty reason means carried.
    std::unordered_map<std::string_view, std::string_view> properties;
    std::string_view skippedClass;
};

using Map = std::unordered_map<std::string_view, ClassInfo>;

constexpr std::string_view NoHome = "marquees are a mix now (plan 5.7)";

void Carry(ClassInfo& info, std::initializer_list<std::string_view> names)
{
    for (const std::string_view name : names)
        info.properties[name] = {};
}

void Skip(ClassInfo& info, std::string_view reason, std::initializer_list<std::string_view> names)
{
    for (const std::string_view name : names)
        info.properties[name] = reason;
}

void CarryFallback(ClassInfo& info)
{
    Carry(info, {"Source", "RegionOverride", "PreferredDimensions", "DimensionTolerance", "DimensionMatchMode"});
}

// The strings of the game's media property names must outlive the map: they are kept here.
const std::array<std::string, ImportMediaKinds::Count>& SourceNames()
{
    static const std::array<std::string, ImportMediaKinds::Count> names = [] {
        std::array<std::string, ImportMediaKinds::Count> result;
        for (std::size_t i = 0; i < result.size(); ++i)
            result[i] = "SourceImageFor" + ImportMediaKinds::PathProperty(i);
        return result;
    }();
    return names;
}

const Map& Classes()
{
    static const Map classes = [] {
        Map m;
        {
            ClassInfo& c = m["BatoceraProject"];
            Carry(c, {"ProjectName", "PixelcadeMarqueesSourcePath", "TargetRomsPath"});
            Skip(c, "marquees are a mix now (plan 5.7)", {"UsesHighResMarquees", "CreatedMarqueesSourcePath"});
            Skip(c, "it is the LaunchBox folder of the scrape cache", {"LaunchBoxDataPath"});
            Skip(c, "a counter that is computed", {"SystemSystemCount", "IncludedSystemCount", "TotalGameCount", "IncludedGameCount"});
        }
        m["BatoceraConfig"];
        {
            ClassInfo& c = m["BatoceraImageRef"];
            Carry(c, {"UseInImport", "UseForShare", "UseForRoms", "UseForMetaData", "MediaSearchPattern", "MetaDataMode", "Filename"});
            Skip(c, "building disk images was dropped", {"UseForBoot"});
        }
        {
            ClassInfo& c = m["BatoceraShareRef"];
            Carry(c, {"UseInImport", "UseForShare", "UseForRoms", "UseForMetaData", "MediaSearchPattern", "MetaDataMode", "ShareFolder"});
        }
        {
            ClassInfo& c = m["BatoceraPlatform"];
            Skip(c, "a system exists because its system object exists", {"Platform"});
        }
        Carry(m["MetaDataMapEntry"], {"SrcTag", "DstTag"});
        {
            ClassInfo& c = m["BatoceraSystem"];
            Carry(c, {"IsIncluded", "MaxGamesToKeep"});
            Skip(c, "the system table knows the Pixelcade id; marquees are matched by the scraper", {"PixelcadeID", "PixelcadeMarqueePath"});
            Skip(c, "a counter that is computed", {"GameCount", "IncludedGameCount"});
        }
        {
            ClassInfo& c = m["BatoceraGame"];
            Carry(c, {"IsIncluded", "MakeFavorite", "MakeKidGame", "OurRanking", "RomPath", "Name", "Description", "Rating", "ReleaseDate", "Developer",
                      "Publisher", "Genre", "GenreId", "Players", "Language", "Region", "PlayMode", "Family", "ArcadeSystemName", "SortName", "Tags",
                      "ScreenScraperId", "GameId", "Crc32", "Md5", "CheevosHash", "CheevosId", "IsFavorite", "IsHidden", "IsKidGame", "PlayCount",
                      "LastPlayed", "GameTime", "MultiDisk", "CustomMediaPaths", "SourceImageForRom"});
            for (std::size_t i = 0; i < ImportMediaKinds::Count; ++i)
            {
                c.properties[ImportMediaKinds::PathProperty(i)] = {};
                c.properties[SourceNames()[i]] = {};
            }
            Skip(c, NoHome, {"PixelcadeMarqueePath", "GeneratedMarqueePath"});
            Skip(c, "it was never filled in", {"ContentHash"});
        }

        {
            ClassInfo& c = m["RetroScraperProject"];
            Carry(c, {"ImageCacheRoot", "DownloadedImageCacheRoot", "OutputGameLocationRoot"});
            Skip(c, "the games come from the project", {"ReferenceGameLocationRoot"});
        }
        Carry(m["RetroScraperConfig"], {"RegionPriority", "DefaultSource", "ScreenScraperCacheRefreshDays"});
        Carry(m["RetroScraperSystemConfig"], {"SpecificSystems", "Category"});
        m["RetroScraperGameConfig"];
        {
            ClassInfo& c = m["RetroScraperGameMediaConfig"];
            CarryFallback(c);
            Carry(c, {"MediaType", "OutputTag", "Priority"});
        }
        {
            ClassInfo& c = m["GameMediaFallback"];
            CarryFallback(c);
            Carry(c, {"MediaType"});
        }
        {
            ClassInfo& c = m["SystemMediaFallback"];
            CarryFallback(c);
            Carry(c, {"MediaType"});
        }
        {
            ClassInfo& c = m["StaticFileFallback"];
            CarryFallback(c);
            Carry(c, {"MediaFile"});
        }
        {
            ClassInfo& c = m["RetroScraperSystemMediaConfig"];
            CarryFallback(c);
            Carry(c, {"MediaType"});
        }
        Carry(m["RetroScraperGameMixConfig"], {"OutputTag", "Mix"});
        for (const std::string_view shader : {"ShaderProcessedGameImageConfig", "ProcessedGameImageConfig", "ShaderEffectImageOp"})
            m[shader].skippedClass = "shaders are not ported (plan 5.3)";
        m["ScrapedData"];
        Carry(m["RetroScraperSystem"], {"System"});
        {
            ClassInfo& c = m["RetroScraperGame"];
            Carry(c, {"RomPath", "GameName", "Crc32", "Md5", "ScreenScraperGameId"});
            Skip(c, "the staleness tags of generated pictures, which are composed live now (D29)", {"ProcessedImageTags"});
        }
        {
            ClassInfo& c = m["RetroScraperGameMedia"];
            Carry(c, {"SourceUrl", "Crc", "Region", "StorageLocation", "FileSize", "Source", "ConfigRef", "Locked", "MediaType", "HasAlternatives"});
        }
        {
            ClassInfo& c = m["RetroScraperSystemMedia"];
            Carry(c, {"SourceUrl", "Crc", "Region", "StorageLocation", "FileSize", "Source", "MediaType"});
        }
        m["MixData"];
        Carry(m["MixImage"], {"CanvasPixelSize"});
        Carry(m["MixImageFallback"], {"CanvasPixelSize"});
        Carry(m["MixLayer"], {"MediaConfig", "TextureFilter"});
        m["MixMediaSources"];
        for (const std::string_view source : {"MixGameMediaSource", "MixSystemMediaSource"})
        {
            ClassInfo& c = m[source];
            CarryFallback(c);
            Carry(c, {"MediaType"});
        }
        Carry(m["RetroScraperStaticImageConfig"], {"ImagePath"});
        Carry(m["GDEImageClip"], {"Anchor", "Size"});
        Carry(m["GDEImageResize"], {"Method", "TargetWidth", "TargetHeight", "ScaleWidth", "ScaleHeight"});
        Carry(m["GDEImageTransform"], {"Translation", "Rotation"});
        Carry(m["GDETransformComponent"], {"Pos", "Anchor", "Origin", "Rotation", "Scale", "SizeMode", "FitSize"});
        Carry(m["GDEDisplayComponent"], {"Visible", "Opacity", "ZIndex"});
        return m;
    }();
    return classes;
}

const std::unordered_set<std::string_view>& Housekeeping()
{
    static const std::unordered_set<std::string_view> names{"UniqueId", "uniqueId", "ChildOrderVal", "ChildOrder", "CreatedBy", "CreationDate", "LastModifiedBy",
                                                          "LastModifiedDate", "CurrentFilename", "Comments", "IsChildListDirty", "ChildrenDirtyCount",
                                                          "Required", "children"};
    return names;
}

} // namespace

bool LegacySchema::IsKnownClass(std::string_view type)
{
    return Classes().contains(type);
}

std::string_view LegacySchema::SkippedClassReason(std::string_view type)
{
    const auto found = Classes().find(type);
    return found == Classes().end() ? std::string_view() : found->second.skippedClass;
}

bool LegacySchema::IsStructure(std::string_view key)
{
    return key == "$type" || key == "GDEName" || key == "objectName" || key == "UniqueId" || key == "uniqueId" || key == "Children" || key == "Components";
}

LegacyPropertyInfo LegacySchema::Classify(std::string_view type, std::string_view property)
{
    if (Housekeeping().contains(property))
        return {LegacyPropertyUse::Housekeeping, {}};
    const auto found = Classes().find(type);
    if (found == Classes().end())
        return {LegacyPropertyUse::Unknown, {}};
    const auto prop = found->second.properties.find(property);
    if (prop == found->second.properties.end())
        return {LegacyPropertyUse::Unknown, {}};
    if (prop->second.empty())
        return {LegacyPropertyUse::Carried, {}};
    return {LegacyPropertyUse::Skipped, prop->second};
}

} // namespace RetroManager
