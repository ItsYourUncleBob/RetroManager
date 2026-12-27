#include "GameLists/GameListMerger.h"

#include <format>
#include <string_view>
#include <unordered_map>

#include "Export/RomArtifacts.h"
#include "XmlDocument.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::XmlDocument;
using GenericData::XmlLoadOptions;
using GenericData::XmlNode;

namespace
{

// Sets the text of the element `tag` of the entry, creating it at the end; true when something changed.
bool SetText(XmlNode& entry, std::string_view tag, const std::string& value)
{
    XmlNode child = entry.Child(tag);
    if (child.IsNull())
    {
        child = entry.AppendChild(tag);
        child.SetText(value);
        return true;
    }
    if (child.Text() == value)
        return false;
    child.SetText(value);
    return true;
}

// Text fields: written when the project has a value; a project that has none never blanks what the destination has.
bool SetTextIfSet(XmlNode& entry, std::string_view tag, const std::string& value)
{
    return value.empty() ? false : SetText(entry, tag, value);
}

bool SetIntIfSet(XmlNode& entry, std::string_view tag, std::int32_t value)
{
    return value == 0 ? false : SetText(entry, tag, std::to_string(value));
}

bool SetFloatIfSet(XmlNode& entry, std::string_view tag, float value)
{
    return value == 0.0f ? false : SetText(entry, tag, std::format("{}", value));
}

// A flag the project owns: "true" when set; when it is not, the element is removed (an entry that is new has none to remove).
bool SetFlag(XmlNode& entry, std::string_view tag, bool value)
{
    if (value)
        return SetText(entry, tag, "true");
    XmlNode child = entry.Child(tag);
    if (child.IsNull())
        return false;
    entry.RemoveChild(child);
    return true;
}

bool SetCount(XmlNode& entry, std::string_view tag, std::int32_t value)
{
    if (value != 0)
        return SetText(entry, tag, std::to_string(value));
    XmlNode child = entry.Child(tag);
    if (child.IsNull())
        return false;
    entry.RemoveChild(child);
    return true;
}

bool SetTextOrRemove(XmlNode& entry, std::string_view tag, const std::string& value)
{
    if (!value.empty())
        return SetText(entry, tag, value);
    XmlNode child = entry.Child(tag);
    if (child.IsNull())
        return false;
    entry.RemoveChild(child);
    return true;
}

// The <path> of an element as the clean path below the system folder ("./a/b.sfc" gives "a/b.sfc").
std::string CleanPath(const std::string& text)
{
    return RomArtifacts::CleanGameListPath(text);
}

bool IsRetiredRom(const GameListMergeInput& input, const std::string& path)
{
    if (path.empty())
        return false;
    if (input.retiredRomFiles.contains(path))
        return true;
    // A folder game: a retired file below it.
    const std::string prefix = path + "/";
    const auto it = input.retiredRomFiles.lower_bound(prefix);
    return it != input.retiredRomFiles.end() && it->starts_with(prefix);
}

// Writes the project's values into an entry. `isNew`: the entry did not exist.
bool UpdateEntry(XmlNode& entry, const GameListMergeGame& game, const GameListMergeInput& input, bool isNew)
{
    const ImportGameValues& v = *game.values;
    bool changed = false;
    if (isNew)
    {
        if (v.gameId != 0)
            entry.SetAttribute("id", std::to_string(v.gameId));
        SetText(entry, "path", game.path);
    }
    else if (v.gameId != 0 && !entry.HasAttribute("id"))
    {
        entry.SetAttribute("id", std::to_string(v.gameId));
        changed = true;
    }
    changed |= SetTextIfSet(entry, "name", v.name);
    changed |= SetTextIfSet(entry, "desc", v.description);
    changed |= SetFloatIfSet(entry, "rating", v.rating);
    changed |= SetTextIfSet(entry, "releasedate", v.releaseDate);
    changed |= SetTextIfSet(entry, "developer", v.developer);
    changed |= SetTextIfSet(entry, "publisher", v.publisher);
    changed |= SetTextIfSet(entry, "genre", v.genre);
    changed |= SetIntIfSet(entry, "genreid", v.genreId);
    changed |= SetTextIfSet(entry, "players", v.players);
    changed |= SetTextIfSet(entry, "lang", v.language);
    changed |= SetTextIfSet(entry, "region", v.region);
    changed |= SetTextIfSet(entry, "mode", v.playMode);
    changed |= SetTextIfSet(entry, "family", v.family);
    changed |= SetTextIfSet(entry, "arcadesystemname", v.arcadeSystemName);
    changed |= SetTextIfSet(entry, "sortname", v.sortName);
    changed |= SetTextIfSet(entry, "tags", v.tags);
    changed |= SetIntIfSet(entry, "id", v.screenScraperId);
    changed |= SetTextIfSet(entry, "crc32", v.crc32);
    changed |= SetTextIfSet(entry, "md5", v.md5);
    changed |= SetTextIfSet(entry, "cheevosHash", v.cheevosHash);
    changed |= SetIntIfSet(entry, "cheevosId", v.cheevosId);

    // The device's state: kept as found on an entry that exists, written from the project on a new one (or when the destination does not
    // keep it). The project's own wishes (make favourite, make kid game) are all it says about the two flags.
    if (isNew)
    {
        SetFlag(entry, "favorite", game.makeFavorite);
        SetFlag(entry, "hidden", v.isHidden);
        SetFlag(entry, "kidgame", game.makeKidGame);
        SetCount(entry, "playcount", v.playCount);
        SetTextOrRemove(entry, "lastplayed", v.lastPlayed);
        SetCount(entry, "gametime", v.gameTime);
        SetTextOrRemove(entry, "multidisk", v.multiDisk);
    }
    else if (!input.keepDeviceState)
    {
        changed |= SetFlag(entry, "favorite", game.makeFavorite);
        changed |= SetFlag(entry, "hidden", v.isHidden);
        changed |= SetFlag(entry, "kidgame", game.makeKidGame);
        changed |= SetCount(entry, "playcount", v.playCount);
        changed |= SetTextOrRemove(entry, "lastplayed", v.lastPlayed);
        changed |= SetCount(entry, "gametime", v.gameTime);
        changed |= SetTextOrRemove(entry, "multidisk", v.multiDisk);
    }

    // Tags that point at a file an earlier export wrote and that is gone (and that is not what the project publishes now).
    if (!input.retiredFiles.empty())
    {
        for (XmlNode child : entry.Children())
        {
            const std::string name = child.Name();
            if (name == "path")
                continue;
            bool published = false;
            if (input.writeMedia)
            {
                for (const auto& [tag, path] : game.media)
                    published = published || tag == name;
            }
            if (!published && input.retiredFiles.contains(CleanPath(child.Text())))
            {
                entry.RemoveChild(child);
                changed = true;
            }
        }
    }
    if (input.writeMedia)
    {
        for (const auto& [tag, path] : game.media)
            changed |= SetText(entry, tag, path);
    }
    return changed;
}

} // namespace

std::expected<GameListMergeResult, Error> GameListMerger::Merge(const GameListMergeInput& input)
{
    XmlDocument document;
    XmlNode root;
    if (input.hasExisting && input.existingText.find_first_not_of(" \t\r\n\xEF\xBB\xBF") != std::string::npos)
    {
        XmlLoadOptions options;
        options.keepComments = true;
        std::expected<XmlDocument, Error> loaded = XmlDocument::LoadString(input.existingText, "gamelist.xml", options);
        if (!loaded)
            return std::unexpected(loaded.error());
        document = std::move(*loaded);
        root = document.DocumentElement();
        if (root.IsNull() || root.Name() != "gameList")
            return std::unexpected(Error("the game list does not have a <gameList> root element", "gamelist.xml"));
    }
    else
    {
        root = document.Root().AppendChild("gameList");
    }

    // The existing entries by path (the first of a path wins), as the import reads them.
    std::unordered_map<std::string, XmlNode> byPath;
    std::vector<XmlNode> gameEntries;
    for (XmlNode entry : root.Children("game"))
    {
        gameEntries.push_back(entry);
        byPath.emplace(CleanPath(entry.ChildText("path")), entry);
    }

    GameListMergeResult result;
    std::unordered_map<std::string, bool> claimed;
    for (const GameListMergeGame& game : input.games)
    {
        const std::string key = CleanPath(game.path);
        claimed.emplace(key, true);
        const auto found = byPath.find(key);
        if (found == byPath.end())
        {
            XmlNode entry = root.AppendChild("game");
            UpdateEntry(entry, game, input, true);
            byPath.emplace(key, entry);
            ++result.added;
        }
        else
        {
            XmlNode entry = found->second;
            if (UpdateEntry(entry, game, input, false))
                ++result.updated;
        }
    }
    for (XmlNode entry : gameEntries)
    {
        const std::string key = CleanPath(entry.ChildText("path"));
        if (claimed.contains(key) || !IsRetiredRom(input, key))
            continue;
        root.RemoveChild(entry);
        ++result.removed;
    }
    result.text = document.ToString();
    return result;
}

} // namespace RetroManager
