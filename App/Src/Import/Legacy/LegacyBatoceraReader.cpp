#include "Import/Legacy/LegacyBatoceraReader.h"

#include <array>
#include <string>
#include <unordered_map>

#include "Import/ImportMediaKinds.h"
#include "Import/Legacy/LegacyObjectReader.h"
#include "Import/Legacy/LegacySchema.h"
#include "Import/Legacy/LegacyValues.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::JsonValue;

namespace
{

// The carried properties of a BatoceraGame, by code.
enum class GameField : int
{
    IsIncluded,
    MakeFavorite,
    MakeKidGame,
    OurRanking,
    RomPath,
    Name,
    Description,
    Rating,
    ReleaseDate,
    Developer,
    Publisher,
    Genre,
    GenreId,
    Players,
    Language,
    Region,
    PlayMode,
    Family,
    ArcadeSystemName,
    SortName,
    Tags,
    ScreenScraperId,
    GameId,
    Crc32,
    Md5,
    CheevosHash,
    CheevosId,
    IsFavorite,
    IsHidden,
    IsKidGame,
    PlayCount,
    LastPlayed,
    GameTime,
    MultiDisk,
    CustomMediaPaths,
    SourceRom,
    // MediaFirst + i is the path of media kind i, SourceFirst + i the source of it.
    MediaFirst,
    SourceFirst = MediaFirst + static_cast<int>(ImportMediaKinds::Count)
};

const std::unordered_map<std::string, int>& GameFields()
{
    static const std::unordered_map<std::string, int> fields = [] {
        std::unordered_map<std::string, int> map;
        const std::array<std::pair<const char*, GameField>, 36> names{{
            {"IsIncluded", GameField::IsIncluded},
            {"MakeFavorite", GameField::MakeFavorite},
            {"MakeKidGame", GameField::MakeKidGame},
            {"OurRanking", GameField::OurRanking},
            {"RomPath", GameField::RomPath},
            {"Name", GameField::Name},
            {"Description", GameField::Description},
            {"Rating", GameField::Rating},
            {"ReleaseDate", GameField::ReleaseDate},
            {"Developer", GameField::Developer},
            {"Publisher", GameField::Publisher},
            {"Genre", GameField::Genre},
            {"GenreId", GameField::GenreId},
            {"Players", GameField::Players},
            {"Language", GameField::Language},
            {"Region", GameField::Region},
            {"PlayMode", GameField::PlayMode},
            {"Family", GameField::Family},
            {"ArcadeSystemName", GameField::ArcadeSystemName},
            {"SortName", GameField::SortName},
            {"Tags", GameField::Tags},
            {"ScreenScraperId", GameField::ScreenScraperId},
            {"GameId", GameField::GameId},
            {"Crc32", GameField::Crc32},
            {"Md5", GameField::Md5},
            {"CheevosHash", GameField::CheevosHash},
            {"CheevosId", GameField::CheevosId},
            {"IsFavorite", GameField::IsFavorite},
            {"IsHidden", GameField::IsHidden},
            {"IsKidGame", GameField::IsKidGame},
            {"PlayCount", GameField::PlayCount},
            {"LastPlayed", GameField::LastPlayed},
            {"GameTime", GameField::GameTime},
            {"MultiDisk", GameField::MultiDisk},
            {"CustomMediaPaths", GameField::CustomMediaPaths},
            {"SourceImageForRom", GameField::SourceRom},
        }};
        for (const auto& [name, field] : names)
            map.emplace(name, static_cast<int>(field));
        for (std::size_t i = 0; i < ImportMediaKinds::Count; ++i)
        {
            map.emplace(ImportMediaKinds::PathProperty(i), static_cast<int>(GameField::MediaFirst) + static_cast<int>(i));
            map.emplace("SourceImageFor" + ImportMediaKinds::PathProperty(i), static_cast<int>(GameField::SourceFirst) + static_cast<int>(i));
        }
        return map;
    }();
    return fields;
}

void SetField(LegacyGame& game, int code, const JsonValue& value)
{
    ImportGameValues& v = game.values;
    const JsonValue* p = &value;
    const int mediaFirst = static_cast<int>(GameField::MediaFirst);
    const int sourceFirst = static_cast<int>(GameField::SourceFirst);
    if (code >= sourceFirst)
    {
        game.mediaSourceIds[static_cast<std::size_t>(code - sourceFirst)] = LegacyValues::Id(p);
        return;
    }
    if (code >= mediaFirst)
    {
        v.media[static_cast<std::size_t>(code - mediaFirst)] = LegacyValues::Text(p);
        return;
    }
    switch (static_cast<GameField>(code))
    {
    case GameField::IsIncluded: game.isIncluded = LegacyValues::Bool(p, false); break;
    case GameField::MakeFavorite: game.makeFavorite = LegacyValues::Bool(p, false); break;
    case GameField::MakeKidGame: game.makeKidGame = LegacyValues::Bool(p, false); break;
    case GameField::OurRanking: game.ourRanking = LegacyValues::Int(p, -1); break;
    case GameField::RomPath: v.romPath = LegacyValues::Text(p); break;
    case GameField::Name: v.name = LegacyValues::Text(p); break;
    case GameField::Description: v.description = LegacyValues::Text(p); break;
    case GameField::Rating: v.rating = LegacyValues::Float(p, 0.0f); break;
    case GameField::ReleaseDate: v.releaseDate = LegacyValues::Text(p); break;
    case GameField::Developer: v.developer = LegacyValues::Text(p); break;
    case GameField::Publisher: v.publisher = LegacyValues::Text(p); break;
    case GameField::Genre: v.genre = LegacyValues::Text(p); break;
    case GameField::GenreId: v.genreId = LegacyValues::Int(p, 0); break;
    case GameField::Players: v.players = LegacyValues::Text(p); break;
    case GameField::Language: v.language = LegacyValues::Text(p); break;
    case GameField::Region: v.region = LegacyValues::Text(p); break;
    case GameField::PlayMode: v.playMode = LegacyValues::Text(p); break;
    case GameField::Family: v.family = LegacyValues::Text(p); break;
    case GameField::ArcadeSystemName: v.arcadeSystemName = LegacyValues::Text(p); break;
    case GameField::SortName: v.sortName = LegacyValues::Text(p); break;
    case GameField::Tags: v.tags = LegacyValues::Text(p); break;
    case GameField::ScreenScraperId: v.screenScraperId = LegacyValues::Int(p, 0); break;
    case GameField::GameId: v.gameId = LegacyValues::Int(p, 0); break;
    case GameField::Crc32: v.crc32 = LegacyValues::Text(p); break;
    case GameField::Md5: v.md5 = LegacyValues::Text(p); break;
    case GameField::CheevosHash: v.cheevosHash = LegacyValues::Text(p); break;
    case GameField::CheevosId: v.cheevosId = LegacyValues::Int(p, 0); break;
    case GameField::IsFavorite: v.isFavorite = LegacyValues::Bool(p, false); break;
    case GameField::IsHidden: v.isHidden = LegacyValues::Bool(p, false); break;
    case GameField::IsKidGame: v.isKidGame = LegacyValues::Bool(p, false); break;
    case GameField::PlayCount: v.playCount = LegacyValues::Int(p, 0); break;
    case GameField::LastPlayed: v.lastPlayed = LegacyValues::Text(p); break;
    case GameField::GameTime: v.gameTime = LegacyValues::Int(p, 0); break;
    case GameField::MultiDisk: v.multiDisk = LegacyValues::Text(p); break;
    case GameField::CustomMediaPaths:
        if (p->IsObject())
        {
            for (const JsonValue::Member& member : p->Members())
                v.customMedia[member.first] = LegacyValues::Text(&member.second);
        }
        break;
    case GameField::SourceRom: game.romSourceId = LegacyValues::Id(p); break;
    default: break;
    }
}

LegacyGame ReadGame(const JsonValue& node, LegacyReport& report)
{
    LegacyGame game;
    game.itemName = LegacyObjectReader::NameOf(node);
    const std::unordered_map<std::string, int>& fields = GameFields();
    for (const JsonValue::Member& member : node.Members())
    {
        if (LegacySchema::IsStructure(member.first))
            continue;
        const auto field = fields.find(member.first);
        if (field != fields.end())
            SetField(game, field->second, member.second);
        else
            LegacyObjectReader::CountOtherProperty("BatoceraGame", member.first, member.second, game.itemName, report);
    }
    report.Read("BatoceraGame");
    if (game.values.name.empty())
        game.values.name = game.itemName;
    return game;
}

// Reads a BatoceraSystem and, flattened after it, any system found inside it.
void ReadSystem(const JsonValue& node, bool nested, std::vector<LegacySystem>& systems, LegacyReport& report)
{
    LegacySystem system;
    system.name = LegacyObjectReader::NameOf(node);
    system.wasNested = nested;
    for (const JsonValue::Member& member : node.Members())
    {
        if (LegacySchema::IsStructure(member.first))
            continue;
        if (member.first == "IsIncluded")
            system.isIncluded = LegacyValues::Bool(&member.second, false);
        else if (member.first == "MaxGamesToKeep")
            system.maxGamesToKeep = LegacyValues::Int(&member.second, 0);
        else
            LegacyObjectReader::CountOtherProperty("BatoceraSystem", member.first, member.second, system.name, report);
    }
    report.Read("BatoceraSystem");
    std::vector<const JsonValue*> nestedSystems;
    for (const JsonValue& child : LegacyObjectReader::ChildrenOf(node))
    {
        const std::string type = LegacyObjectReader::TypeOf(child);
        if (type == "BatoceraGame")
            system.games.push_back(ReadGame(child, report));
        else if (type == "BatoceraSystem")
            nestedSystems.push_back(&child);
        else
            report.UnknownClass(type.empty() ? "(no class)" : type);
    }
    systems.push_back(std::move(system));
    for (const JsonValue* inner : nestedSystems)
        ReadSystem(*inner, true, systems, report);
}

void ReadConfig(const JsonValue& node, LegacyBatoceraProject& project, LegacyReport& report)
{
    report.Read("BatoceraConfig");
    for (const JsonValue& child : LegacyObjectReader::ChildrenOf(node))
    {
        const std::string type = LegacyObjectReader::TypeOf(child);
        if (type == "BatoceraImageRef" || type == "BatoceraShareRef")
            project.sources.push_back(LegacyObjectReader::Read(child, report));
        else if (type == "BatoceraPlatform")
        {
            report.Read("BatoceraPlatform");
            ++project.platforms;
        }
        else
            report.UnknownClass(type.empty() ? "(no class)" : type);
    }
}

std::expected<LegacyBatoceraProject, Error> FromRoot(const JsonValue& root, const std::filesystem::path& file, LegacyReport& report)
{
    if (const std::expected<void, Error> checked = LegacyObjectReader::CheckRoot(root, "BatoceraProject", "a BatoceraManager project", file); !checked)
        return std::unexpected(checked.error());
    LegacyBatoceraProject project;
    report.Read("BatoceraProject");
    for (const JsonValue::Member& member : root.Members())
    {
        if (LegacySchema::IsStructure(member.first))
            continue;
        if (member.first == "ProjectName")
            project.projectName = LegacyValues::Text(&member.second);
        else if (member.first == "PixelcadeMarqueesSourcePath")
            project.pixelcadeMarqueesSourcePath = LegacyValues::Text(&member.second);
        else if (member.first == "TargetRomsPath")
            project.targetRomsPath = LegacyValues::Text(&member.second);
        else
            LegacyObjectReader::CountOtherProperty("BatoceraProject", member.first, member.second, project.projectName, report);
    }
    for (const JsonValue& child : LegacyObjectReader::ChildrenOf(root))
    {
        const std::string type = LegacyObjectReader::TypeOf(child);
        if (type == "BatoceraConfig")
            ReadConfig(child, project, report);
        else if (type == "BatoceraSystem")
            ReadSystem(child, false, project.systems, report);
        else
            report.UnknownClass(type.empty() ? "(no class)" : type);
    }
    return project;
}

} // namespace

std::expected<LegacyBatoceraProject, Error> LegacyBatoceraReader::Read(const std::filesystem::path& file, LegacyReport& report)
{
    const std::expected<JsonValue, Error> root = LegacyObjectReader::LoadFile(file);
    if (!root)
        return std::unexpected(root.error());
    return FromRoot(*root, file, report);
}

std::expected<LegacyBatoceraProject, Error> LegacyBatoceraReader::ReadText(std::string_view text, const std::filesystem::path& file, LegacyReport& report)
{
    const std::expected<JsonValue, Error> root = LegacyObjectReader::ParseText(text, file);
    if (!root)
        return std::unexpected(root.error());
    return FromRoot(*root, file, report);
}

} // namespace RetroManager
