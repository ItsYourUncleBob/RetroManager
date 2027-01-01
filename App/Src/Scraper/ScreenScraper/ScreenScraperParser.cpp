#include "Scraper/ScreenScraper/ScreenScraperParser.h"

#include <array>
#include <charconv>
#include <cstdint>

#include "JsonParser.h"
#include "StringUtil.h"

using GenericData::JsonParser;
using GenericData::JsonValue;

namespace RetroManager
{

namespace
{

constexpr std::array<std::string_view, 4> PreferredRegions = {"wor", "us", "eu", "ss"};

// A string, a number or a bool as text; empty for anything else and for a missing value.
std::string Text(const JsonValue* value)
{
    if (value == nullptr)
        return {};
    switch (value->GetKind())
    {
    case JsonValue::Kind::String: return std::string(value->AsString());
    case JsonValue::Kind::Number: return std::string(value->NumberText());
    case JsonValue::Kind::Bool: return value->AsBool() ? "1" : "0";
    default: return {};
    }
}

std::int64_t Integer(const JsonValue* value)
{
    const std::string text = Text(value);
    std::int64_t number = 0;
    std::from_chars(text.data(), text.data() + text.size(), number);
    return number;
}

std::uint64_t Unsigned(const JsonValue* value)
{
    const std::string text = Text(value);
    std::uint64_t number = 0;
    std::from_chars(text.data(), text.data() + text.size(), number);
    return number;
}

// A flag given as a string or a boolean; no value when it is absent or is neither true nor false.
std::optional<bool> Flag(const JsonValue* value)
{
    const std::string text = Text(value);
    if (text == "1" || GenericData::StringUtil::EqualsIgnoreCase(text, "true"))
        return true;
    if (text == "0" || GenericData::StringUtil::EqualsIgnoreCase(text, "false"))
        return false;
    return std::nullopt;
}

// The "response" object of a parsed answer, or null.
const JsonValue* Response(const JsonValue& root)
{
    const JsonValue* response = root.Find("response");
    return response != nullptr && response->IsObject() ? response : nullptr;
}

const JsonValue* Member(const JsonValue* object, std::string_view key)
{
    return object != nullptr ? object->Find(key) : nullptr;
}

void ParseMedias(const JsonValue* medias, std::vector<ScreenScraperMediaEntry>& out)
{
    if (medias == nullptr || !medias->IsArray())
        return;
    for (const JsonValue& item : medias->Items())
    {
        if (!item.IsObject())
            continue;
        ScreenScraperMediaEntry entry;
        entry.type = Text(item.Find("type"));
        entry.parent = Text(item.Find("parent"));
        entry.region = Text(item.Find("region"));
        entry.support = Text(item.Find("support"));
        entry.crc = Text(item.Find("crc"));
        entry.md5 = Text(item.Find("md5"));
        entry.sha1 = Text(item.Find("sha1"));
        entry.size = Unsigned(item.Find("size"));
        entry.format = Text(item.Find("format"));
        out.push_back(std::move(entry));
    }
}

} // namespace

std::string ScreenScraperParser::LocalizedName(const JsonValue* names)
{
    if (names == nullptr)
        return {};
    if (names->IsString())
        return std::string(names->AsString());
    if (names->IsArray())
    {
        std::string first;
        for (const std::string_view region : PreferredRegions)
        {
            for (const JsonValue& item : names->Items())
            {
                if (!item.IsObject())
                    continue;
                if (first.empty())
                    first = Text(item.Find("text"));
                if (GenericData::StringUtil::EqualsIgnoreCase(Text(item.Find("region")), region))
                    return Text(item.Find("text"));
            }
        }
        return first;
    }
    if (names->IsObject())
    {
        for (const std::string_view region : PreferredRegions)
        {
            for (const JsonValue::Member& member : names->Members())
            {
                if (GenericData::StringUtil::ToLowerAscii(member.first).find(region) != std::string::npos)
                    return Text(&member.second);
            }
        }
        if (!names->Members().empty())
            return Text(&names->Members().front().second);
    }
    return {};
}

std::expected<ScreenScraperUserInfo, ScreenScraperError> ScreenScraperParser::ParseUserInfo(std::string_view body)
{
    const auto root = JsonParser::Parse(body);
    if (!root || !root->IsObject())
        return std::unexpected(ScreenScraperError::ParseError);
    const JsonValue* user = Member(Response(*root), "ssuser");
    if (user == nullptr || !user->IsObject())
        return std::unexpected(ScreenScraperError::ParseError);

    ScreenScraperUserInfo info;
    info.valid = true;
    info.maxThreads = static_cast<int>(Integer(user->Find("maxthreads")));
    if (info.maxThreads < 1)
        info.maxThreads = 1;
    // The wire document says "requestspermin" and "requeststodayok"; the API bindings say "maxrequestspermin" and "requeststoday". Both
    // spellings are accepted.
    info.requestsPerMinute = static_cast<int>(Integer(user->Find(user->Find("requestspermin") != nullptr ? "requestspermin" : "maxrequestspermin")));
    info.maxRequestsPerDay = Integer(user->Find("maxrequestsperday"));
    info.requestsToday = Integer(user->Find(user->Find("requeststoday") != nullptr ? "requeststoday" : "requeststodayok"));
    info.requestsFailedToday = Integer(user->Find("requestskotoday"));
    info.maxFailedRequestsPerDay = Integer(user->Find("maxrequestskoperday"));
    info.level = static_cast<int>(Integer(user->Find("niveau")));
    info.maxDownloadSpeed = static_cast<int>(Integer(user->Find("maxdownloadspeed")));
    info.favouriteRegion = Text(user->Find("favregion"));
    return info;
}

std::expected<ScreenScraperGameInfo, ScreenScraperError> ScreenScraperParser::ParseGameInfo(std::string_view body)
{
    const auto root = JsonParser::Parse(body);
    if (!root || !root->IsObject())
        return std::unexpected(ScreenScraperError::ParseError);
    const JsonValue* response = Response(*root);
    if (response == nullptr)
        return std::unexpected(ScreenScraperError::ParseError);
    const JsonValue* game = response->Find("jeu");
    // A well-formed answer without a game: no match. (An empty jeu array or object also means that.)
    if (game == nullptr || !game->IsObject() || game->Members().empty())
        return std::unexpected(ScreenScraperError::NotFound);

    ScreenScraperGameInfo info;
    info.gameId = Text(game->Find("id"));
    info.systemId = Text(Member(game->Find("systeme"), "id"));
    info.name = LocalizedName(game->Find("noms"));
    info.notGame = Flag(game->Find("notgame"));
    ParseMedias(game->Find("medias"), info.medias);
    return info;
}

std::expected<std::vector<ScreenScraperSystemInfo>, ScreenScraperError> ScreenScraperParser::ParseSystemList(std::string_view body)
{
    const auto root = JsonParser::Parse(body);
    if (!root || !root->IsObject())
        return std::unexpected(ScreenScraperError::ParseError);
    const JsonValue* systems = Member(Response(*root), "systemes");
    if (systems == nullptr || !systems->IsArray())
        return std::unexpected(ScreenScraperError::ParseError);

    std::vector<ScreenScraperSystemInfo> result;
    for (const JsonValue& item : systems->Items())
    {
        if (!item.IsObject())
            continue;
        ScreenScraperSystemInfo system;
        system.systemId = Text(item.Find("id"));
        system.name = LocalizedName(item.Find("noms"));
        ParseMedias(item.Find("medias"), system.medias);
        result.push_back(std::move(system));
    }
    return result;
}

} // namespace RetroManager
