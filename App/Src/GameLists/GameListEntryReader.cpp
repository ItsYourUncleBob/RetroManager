#include "GameLists/GameListEntryReader.h"

#include <bitset>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <unordered_map>

#include "GameLists/GameListValues.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::StringUtil;
using GenericData::XmlNode;

namespace
{

enum class Field
{
    Path, Name, Desc, Rating, ReleaseDate, Developer, Publisher, Genre, GenreId, Players, Lang, Region, Mode, Family, ArcadeSystemName,
    SortName, Tags, Id, Crc32, Hash, Md5, CheevosHash, CheevosId, Favorite, Hidden, KidGame, PlayCount, LastPlayed, GameTime, MultiDisk,
    Image, Thumbnail, Marquee, Fanart, Boxback, Bezel, Map, Mix, Titleshot, Wheel, Magazine, Cartridge, Boxart, Video, Manual,
    Count
};

const std::unordered_map<std::string, Field>& FieldTable()
{
    static const std::unordered_map<std::string, Field> table = {
        {"path", Field::Path}, {"name", Field::Name}, {"desc", Field::Desc}, {"rating", Field::Rating},
        {"releasedate", Field::ReleaseDate}, {"developer", Field::Developer}, {"publisher", Field::Publisher},
        {"genre", Field::Genre}, {"genreid", Field::GenreId}, {"players", Field::Players}, {"lang", Field::Lang},
        {"region", Field::Region}, {"mode", Field::Mode}, {"family", Field::Family}, {"arcadesystemname", Field::ArcadeSystemName},
        {"sortname", Field::SortName}, {"tags", Field::Tags}, {"id", Field::Id}, {"crc32", Field::Crc32}, {"hash", Field::Hash},
        {"md5", Field::Md5}, {"cheevoshash", Field::CheevosHash}, {"cheevosid", Field::CheevosId}, {"favorite", Field::Favorite},
        {"hidden", Field::Hidden}, {"kidgame", Field::KidGame}, {"playcount", Field::PlayCount}, {"lastplayed", Field::LastPlayed},
        {"gametime", Field::GameTime}, {"multidisk", Field::MultiDisk},
        {"image", Field::Image}, {"thumbnail", Field::Thumbnail}, {"marquee", Field::Marquee}, {"fanart", Field::Fanart},
        {"boxback", Field::Boxback}, {"bezel", Field::Bezel}, {"map", Field::Map}, {"mix", Field::Mix}, {"titleshot", Field::Titleshot},
        {"wheel", Field::Wheel}, {"magazine", Field::Magazine}, {"cartridge", Field::Cartridge}, {"boxart", Field::Boxart},
        {"video", Field::Video}, {"manual", Field::Manual}};
    return table;
}

bool IsMediaField(Field field)
{
    return field >= Field::Image && field <= Field::Manual;
}

// The last file name part of a path without its last extension.
std::string BaseName(std::string_view path)
{
    const std::size_t slash = path.find_last_of("/\\");
    std::string_view name = slash == std::string_view::npos ? path : path.substr(slash + 1);
    const std::size_t dot = name.find_last_of('.');
    if (dot != std::string_view::npos && dot > 0)
        name = name.substr(0, dot);
    return std::string(name);
}

// Applies the text of one tag to the entry.
class Applier
{
public:
    Applier(GameListEntry& entry, std::vector<GameListProblem>& problems, std::size_t index, bool isFolder)
        : m_entry(entry), m_problems(problems), m_index(index), m_isFolder(isFolder)
    {
    }

    void Apply(Field field, std::string_view tag, std::string text)
    {
        switch (field)
        {
        case Field::Path: m_entry.romPath = std::move(text); break;
        case Field::Name: m_entry.name = std::move(text); break;
        case Field::Desc: m_entry.description = std::move(text); break;
        case Field::Rating: ApplyFloat(m_entry.rating, tag, text); break;
        case Field::ReleaseDate: m_entry.releaseDate = std::move(text); break;
        case Field::Developer: m_entry.developer = std::move(text); break;
        case Field::Publisher: m_entry.publisher = std::move(text); break;
        case Field::Genre: m_entry.genre = std::move(text); break;
        case Field::GenreId: ApplyInt(m_entry.genreId, tag, text); break;
        case Field::Players: m_entry.players = std::move(text); break;
        case Field::Lang: m_entry.language = std::move(text); break;
        case Field::Region: m_entry.region = std::move(text); break;
        case Field::Mode: m_entry.playMode = std::move(text); break;
        case Field::Family: m_entry.family = std::move(text); break;
        case Field::ArcadeSystemName: m_entry.arcadeSystemName = std::move(text); break;
        case Field::SortName: m_entry.sortName = std::move(text); break;
        case Field::Tags: m_entry.tags = std::move(text); break;
        case Field::Id: ApplyInt(m_entry.screenScraperId, tag, text); break;
        case Field::Crc32: m_entry.crc32 = std::move(text); break;
        case Field::Hash: m_hash = std::move(text); break;
        case Field::Md5: m_entry.md5 = std::move(text); break;
        case Field::CheevosHash: m_entry.cheevosHash = std::move(text); break;
        case Field::CheevosId: ApplyInt(m_entry.cheevosId, tag, text); break;
        case Field::Favorite: ApplyBool(m_entry.isFavorite, tag, text); break;
        case Field::Hidden: ApplyBool(m_entry.isHidden, tag, text); break;
        case Field::KidGame: ApplyBool(m_entry.isKidGame, tag, text); break;
        case Field::PlayCount: ApplyInt(m_entry.playCount, tag, text); break;
        case Field::LastPlayed: m_entry.lastPlayed = std::move(text); break;
        case Field::GameTime: ApplyInt(m_entry.gameTime, tag, text); break;
        case Field::MultiDisk: m_entry.multiDisk = std::move(text); break;
        case Field::Image: m_entry.image = std::move(text); break;
        case Field::Thumbnail: m_entry.thumbnail = std::move(text); break;
        case Field::Marquee: m_entry.marquee = std::move(text); break;
        case Field::Fanart: m_entry.fanart = std::move(text); break;
        case Field::Boxback: m_entry.boxback = std::move(text); break;
        case Field::Bezel: m_entry.bezel = std::move(text); break;
        case Field::Map: m_entry.map = std::move(text); break;
        case Field::Mix: m_entry.mix = std::move(text); break;
        case Field::Titleshot: m_entry.titleshot = std::move(text); break;
        case Field::Wheel: m_entry.wheel = std::move(text); break;
        case Field::Magazine: m_entry.magazine = std::move(text); break;
        case Field::Cartridge: m_entry.cartridge = std::move(text); break;
        case Field::Boxart: m_entry.boxart = std::move(text); break;
        case Field::Video: m_entry.video = std::move(text); break;
        case Field::Manual: m_entry.manual = std::move(text); break;
        case Field::Count: break;
        }
    }

    // After all tags: the <hash> stands in for a missing <crc32>.
    void Finish()
    {
        if (m_entry.crc32.empty())
            m_entry.crc32 = std::move(m_hash);
    }

    void Report(std::string message)
    {
        GameListProblem problem;
        problem.entryIndex = m_index;
        problem.isFolder = m_isFolder;
        problem.romPath = m_entry.romPath;
        problem.message = std::move(message);
        m_problems.push_back(std::move(problem));
    }

private:
    void ApplyInt(std::int32_t& target, std::string_view tag, const std::string& text)
    {
        if (const std::optional<std::int32_t> value = GameListValues::ParseInt(text))
            target = *value;
        else
            Report(std::format("<{}> is not a number: '{}'", tag, Shorten(text)));
    }

    void ApplyFloat(float& target, std::string_view tag, const std::string& text)
    {
        if (const std::optional<float> value = GameListValues::ParseFloat(text))
            target = *value;
        else
            Report(std::format("<{}> is not a number: '{}'", tag, Shorten(text)));
    }

    void ApplyBool(bool& target, std::string_view tag, const std::string& text)
    {
        if (const std::optional<bool> value = GameListValues::ParseBool(text))
            target = *value;
        else
            Report(std::format("<{}> is not true or false: '{}'", tag, Shorten(text)));
    }

    static std::string Shorten(const std::string& text) { return text.size() <= 40 ? text : text.substr(0, 40) + "..."; }

    GameListEntry& m_entry;
    std::vector<GameListProblem>& m_problems;
    std::size_t m_index;
    bool m_isFolder;
    std::string m_hash;
};

} // namespace

GameListEntry GameListEntryReader::Read(const XmlNode& element, std::size_t index, bool isFolder, std::vector<GameListProblem>& problems)
{
    GameListEntry entry;
    entry.isFolder = isFolder;
    Applier applier(entry, problems, index, isFolder);

    if (const std::optional<std::string> id = element.Attribute("id"))
    {
        if (const std::optional<std::int32_t> value = GameListValues::ParseInt(*id))
            entry.gameId = *value;
        else
            applier.Report(std::format("the id attribute is not a number: '{}'", *id));
    }
    entry.source = element.AttributeOr("source", "");

    const auto& table = FieldTable();
    std::bitset<64> seen;
    for (const XmlNode& child : element.Children())
    {
        const std::string tag = StringUtil::ToLowerAscii(child.Name());
        std::string text = child.Text();
        const auto found = table.find(tag);
        if (found == table.end())
        {
            if (!text.empty())
                entry.mediaPaths[tag] = std::move(text);
            continue;
        }
        const Field field = found->second;
        if (IsMediaField(field) && !text.empty())
            entry.mediaPaths[tag] = text;
        // The first element of a kind decides (as the old firstChildElement did).
        if (seen.test(static_cast<std::size_t>(field)))
            continue;
        seen.set(static_cast<std::size_t>(field));
        applier.Apply(field, tag, std::move(text));
    }
    applier.Finish();

    if (entry.romPath.empty())
        applier.Report("the entry has no <path>");
    if (entry.name.empty())
        entry.name = BaseName(entry.romPath);
    if (entry.name.empty())
        entry.name = std::format("Game_{}", index);
    return entry;
}

} // namespace RetroManager
