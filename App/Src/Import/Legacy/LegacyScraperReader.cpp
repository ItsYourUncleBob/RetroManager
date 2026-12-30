#include "Import/Legacy/LegacyScraperReader.h"

#include <string>

#include "Import/Legacy/LegacyEnums.h"
#include "Import/Legacy/LegacyObjectReader.h"
#include "Import/Legacy/LegacyPlatforms.h"
#include "Import/Legacy/LegacySchema.h"
#include "Import/Legacy/LegacyValues.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::JsonValue;

namespace
{

LegacyScrapedMedia ReadMedia(const JsonValue& node, bool isSystem, LegacyReport& report)
{
    const char* const kind = isSystem ? "RetroScraperSystemMedia" : "RetroScraperGameMedia";
    LegacyScrapedMedia media;
    media.isSystem = isSystem;
    media.name = LegacyObjectReader::NameOf(node);
    // The old defaults: a game picture is a BoxFront, a system picture a SystemLogo (both are enum value 5 and 0).
    media.mediaType = isSystem ? 0 : 5;
    for (const JsonValue::Member& member : node.Members())
    {
        const std::string& key = member.first;
        const JsonValue* value = &member.second;
        if (LegacySchema::IsStructure(key))
            continue;
        if (key == "SourceUrl")
            media.sourceUrl = LegacyValues::Text(value);
        else if (key == "Crc")
            media.crc = LegacyValues::Text(value);
        else if (key == "Region")
            media.region = LegacyValues::Text(value);
        else if (key == "StorageLocation")
            media.storageLocation = LegacyValues::Text(value);
        else if (key == "FileSize")
            media.fileSize = LegacyValues::UInt64(value, 0);
        else if (key == "Source")
        {
            const std::optional<std::int64_t> source = LegacyEnums::Parse("MediaSource", value);
            media.source = source ? static_cast<std::int32_t>(*source) : 0;
        }
        else if (key == "MediaType")
        {
            const std::optional<std::int64_t> type = LegacyEnums::Parse(isSystem ? "SystemImageMediaType" : "GameImageMediaType", value);
            if (type)
                media.mediaType = static_cast<std::int32_t>(*type);
            else
                media.mediaTypeValid = false;
        }
        else if (key == "ConfigRef" && !isSystem)
            media.configRef = LegacyValues::Id(value);
        else if (key == "Locked" && !isSystem)
            media.locked = LegacyValues::Bool(value, false);
        else if (key == "HasAlternatives" && !isSystem)
            media.hasAlternatives = LegacyValues::Bool(value, false);
        else
            LegacyObjectReader::CountOtherProperty(kind, key, *value, media.name, report);
    }
    report.Read(kind);
    return media;
}

LegacyScrapedGame ReadGame(const JsonValue& node, LegacyReport& report)
{
    LegacyScrapedGame game;
    for (const JsonValue::Member& member : node.Members())
    {
        const std::string& key = member.first;
        const JsonValue* value = &member.second;
        if (LegacySchema::IsStructure(key))
            continue;
        if (key == "RomPath")
            game.romPath = LegacyValues::Text(value);
        else if (key == "GameName")
            game.gameName = LegacyValues::Text(value);
        else if (key == "Crc32")
            game.crc32 = LegacyValues::Text(value);
        else if (key == "Md5")
            game.md5 = LegacyValues::Text(value);
        else if (key == "ScreenScraperGameId")
            game.screenScraperGameId = LegacyValues::Text(value);
        else if (key == "ProcessedImageTags")
            game.hadProcessedTags = value->IsObject() && !value->Members().empty();
        else
            LegacyObjectReader::CountOtherProperty("RetroScraperGame", key, *value, game.gameName, report);
    }
    if (game.gameName.empty())
        game.gameName = LegacyObjectReader::NameOf(node);
    report.Read("RetroScraperGame");
    for (const JsonValue& child : LegacyObjectReader::ChildrenOf(node))
    {
        const std::string type = LegacyObjectReader::TypeOf(child);
        if (type == "RetroScraperGameMedia")
            game.media.push_back(ReadMedia(child, false, report));
        else
            report.UnknownClass(type.empty() ? "(no class)" : type);
    }
    return game;
}

LegacyScrapedSystem ReadSystem(const JsonValue& node, LegacyReport& report)
{
    LegacyScrapedSystem system;
    const JsonValue* platform = node.Find("System");
    system.platformText = LegacyValues::Text(platform);
    if (platform == nullptr)
        system.platformNumber = 0;
    else
        system.platformNumber = LegacyPlatforms::Number(platform);
    for (const JsonValue::Member& member : node.Members())
    {
        if (!LegacySchema::IsStructure(member.first) && member.first != "System")
            LegacyObjectReader::CountOtherProperty("RetroScraperSystem", member.first, member.second, system.platformText, report);
    }
    report.Read("RetroScraperSystem");
    for (const JsonValue& child : LegacyObjectReader::ChildrenOf(node))
    {
        const std::string type = LegacyObjectReader::TypeOf(child);
        if (type == "RetroScraperGame")
            system.games.push_back(ReadGame(child, report));
        else if (type == "RetroScraperSystemMedia")
            system.systemMedia.push_back(ReadMedia(child, true, report));
        else
            report.UnknownClass(type.empty() ? "(no class)" : type);
    }
    return system;
}

std::expected<LegacyScraperProject, Error> FromRoot(const JsonValue& root, const std::filesystem::path& file, LegacyReport& report)
{
    if (const std::expected<void, Error> checked = LegacyObjectReader::CheckRoot(root, "RetroScraperProject", "a RetroScraper project", file); !checked)
        return std::unexpected(checked.error());
    LegacyScraperProject project;
    report.Read("RetroScraperProject");
    // The older name of the cache folder is only used when the new one is missing.
    const JsonValue* cache = root.Find("ImageCacheRoot");
    if (cache == nullptr)
        cache = root.Find("DownloadedImageCacheRoot");
    project.imageCacheRoot = LegacyValues::Text(cache);
    project.referenceGameLocationRoot = LegacyValues::Text(root.Find("ReferenceGameLocationRoot"));
    project.outputGameLocationRoot = LegacyValues::Text(root.Find("OutputGameLocationRoot"));
    for (const JsonValue::Member& member : root.Members())
    {
        if (LegacySchema::IsStructure(member.first))
            continue;
        if (member.first == "ImageCacheRoot" || member.first == "DownloadedImageCacheRoot" || member.first == "OutputGameLocationRoot")
            continue;
        LegacyObjectReader::CountOtherProperty("RetroScraperProject", member.first, member.second, {}, report);
    }
    for (const JsonValue& child : LegacyObjectReader::ChildrenOf(root))
    {
        const std::string type = LegacyObjectReader::TypeOf(child);
        if (type == "RetroScraperConfig")
            project.configs.push_back(LegacyObjectReader::Read(child, report));
        else if (type == "MixData")
            project.mixes.push_back(LegacyObjectReader::Read(child, report));
        else if (type == "ScrapedData")
        {
            report.Read("ScrapedData");
            for (const JsonValue& systemNode : LegacyObjectReader::ChildrenOf(child))
            {
                const std::string systemType = LegacyObjectReader::TypeOf(systemNode);
                if (systemType == "RetroScraperSystem")
                    project.systems.push_back(ReadSystem(systemNode, report));
                else
                    report.UnknownClass(systemType.empty() ? "(no class)" : systemType);
            }
        }
        else
            report.UnknownClass(type.empty() ? "(no class)" : type);
    }
    return project;
}

} // namespace

std::expected<LegacyScraperProject, Error> LegacyScraperReader::Read(const std::filesystem::path& file, LegacyReport& report)
{
    const std::expected<JsonValue, Error> root = LegacyObjectReader::LoadFile(file);
    if (!root)
        return std::unexpected(root.error());
    return FromRoot(*root, file, report);
}

std::expected<LegacyScraperProject, Error> LegacyScraperReader::ReadText(std::string_view text, const std::filesystem::path& file, LegacyReport& report)
{
    const std::expected<JsonValue, Error> root = LegacyObjectReader::ParseText(text, file);
    if (!root)
        return std::unexpected(root.error());
    return FromRoot(*root, file, report);
}

} // namespace RetroManager
