#include "Scraper/ScreenScraper/ScreenScraperRawStore.h"

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "FileUtil.h"
#include "JsonParser.h"
#include "JsonValue.h"
#include "Scraper/ScreenScraper/ScreenScraperUrl.h"

using GenericData::Error;
using GenericData::JsonValue;

namespace RetroManager
{

namespace
{

bool IsDroppedKey(std::string_view key)
{
    return key == "ssuser" || key == "serveurs" || key == "header";
}

bool IsValidId(std::string_view id)
{
    return !id.empty() && id.size() <= 64 &&
           std::all_of(id.begin(), id.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-'; });
}

// Members of the game object that nothing planned uses and that make the answer of a popular game about 600 KB.
bool IsDroppedGameKey(std::string_view key)
{
    return key == "hacks" || key == "roms";
}

// `isGame` is true for the object that is the value of "jeu" (the game).
JsonValue Clean(const JsonValue& value, bool isGame = false)
{
    switch (value.GetKind())
    {
    case JsonValue::Kind::String:
        return JsonValue::String(ScreenScraperUrl::Redacted(value.AsString()));
    case JsonValue::Kind::Array:
    {
        std::vector<JsonValue> items;
        items.reserve(value.Items().size());
        for (const JsonValue& item : value.Items())
            items.push_back(Clean(item, false));
        return JsonValue::Array(std::move(items));
    }
    case JsonValue::Kind::Object:
    {
        std::vector<JsonValue::Member> members;
        std::set<std::string> keys;
        for (const JsonValue::Member& member : value.Members())
        {
            if (IsDroppedKey(member.first) || (isGame && IsDroppedGameKey(member.first)))
                continue;
            std::string key = ScreenScraperUrl::Redacted(member.first);
            // Removing a parameter from a key must not make two keys equal.
            for (int n = 2; !keys.insert(key).second; ++n)
                key = ScreenScraperUrl::Redacted(member.first) + "_" + std::to_string(n);
            members.emplace_back(std::move(key), Clean(member.second, member.first == "jeu"));
        }
        return JsonValue::Object(std::move(members));
    }
    default:
        return value;
    }
}

} // namespace

std::expected<std::filesystem::path, Error> ScreenScraperRawStore::Path(const std::filesystem::path& cacheRoot, std::string_view systemId,
                                                                        std::string_view gameId)
{
    if (!IsValidId(systemId))
        return std::unexpected(Error("the system id of a ScreenScraper answer may hold only letters, digits, '_' and '-'"));
    if (!IsValidId(gameId))
        return std::unexpected(Error("the game id of a ScreenScraper answer may hold only letters, digits, '_' and '-'"));
    return cacheRoot / "ScreenScraperCache" / "Raw" / std::string(systemId) / (std::string(gameId) + ".json");
}

std::expected<std::string, Error> ScreenScraperRawStore::Scrub(std::string_view jsonBody)
{
    auto root = GenericData::JsonParser::Parse(jsonBody);
    if (!root)
        return std::unexpected(Error("the ScreenScraper answer is not JSON"));
    try
    {
        return Clean(*root).ToText(false);
    }
    catch (const std::exception&)
    {
        return std::unexpected(Error("the ScreenScraper answer could not be scrubbed"));
    }
}

std::expected<void, Error> ScreenScraperRawStore::Save(const std::filesystem::path& cacheRoot, std::string_view systemId,
                                                       std::string_view gameId, std::string_view jsonBody)
{
    auto path = Path(cacheRoot, systemId, gameId);
    if (!path)
        return std::unexpected(path.error());
    auto text = Scrub(jsonBody);
    if (!text)
        return std::unexpected(text.error());
    std::error_code ec;
    std::filesystem::create_directories(path->parent_path(), ec);
    if (ec)
        return std::unexpected(Error("cannot create the folder of the raw ScreenScraper answers: " + ec.message(), path->parent_path()));
    return GenericData::FileUtil::WriteTextFileAtomic(*path, *text);
}

std::expected<std::optional<std::string>, Error> ScreenScraperRawStore::Load(const std::filesystem::path& cacheRoot, std::string_view systemId,
                                                                             std::string_view gameId)
{
    auto path = Path(cacheRoot, systemId, gameId);
    if (!path)
        return std::unexpected(path.error());
    std::error_code ec;
    if (!std::filesystem::exists(*path, ec))
        return std::optional<std::string>();
    auto text = GenericData::FileUtil::ReadTextFile(*path);
    if (!text)
        return std::unexpected(text.error());
    return std::optional<std::string>(std::move(*text));
}

} // namespace RetroManager
