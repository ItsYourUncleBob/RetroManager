#include "Scraper/Metadata/ScreenScraperTextParser.h"

#include <algorithm>
#include <charconv>
#include <string>

#include "JsonParser.h"
#include "Scraper/Metadata/MetadataDate.h"
#include "Scraper/Metadata/MetadataTextCleaner.h"
#include "StringUtil.h"

using GenericData::Error;
using GenericData::JsonParser;
using GenericData::JsonValue;

namespace RetroManager
{

namespace
{

// A string, a number or a bool as text; empty for anything else.
std::string AsText(const JsonValue* value)
{
    if (value == nullptr)
        return {};
    switch (value->GetKind())
    {
    case JsonValue::Kind::String: return std::string(value->AsString());
    case JsonValue::Kind::Number: return std::string(value->NumberText());
    default: return {};
    }
}

// The text of a value that is a string, or an object with a "text" member.
std::string PlainText(const JsonValue* value)
{
    if (value == nullptr)
        return {};
    if (value->IsObject())
        return MetadataTextCleaner::Clean(AsText(value->Find("text")));
    return MetadataTextCleaner::Clean(AsText(value));
}

// One entry of a list of {key, text}: the key lower case and the cleaned text.
struct Keyed
{
    std::string key;
    std::string text;
};

std::vector<Keyed> KeyedList(const JsonValue* list, std::string_view keyName)
{
    std::vector<Keyed> entries;
    if (list == nullptr || !list->IsArray())
        return entries;
    for (const JsonValue& item : list->Items())
    {
        if (!item.IsObject())
            continue;
        std::string text = MetadataTextCleaner::Clean(AsText(item.Find("text")));
        if (!text.empty())
            entries.push_back({GenericData::StringUtil::ToLowerAscii(AsText(item.Find(keyName))), std::move(text)});
    }
    return entries;
}

// The first entry whose key is in `order` (earlier in the order wins); else the first entry. Null when there are none.
const Keyed* Choose(const std::vector<Keyed>& entries, const std::vector<std::string>& order)
{
    for (const std::string& key : order)
        for (const Keyed& entry : entries)
            if (entry.key == key)
                return &entry;
    return entries.empty() ? nullptr : &entries.front();
}

std::optional<std::string> NameOf(const JsonValue& game, const MetadataPreferences& preferences)
{
    const std::vector<Keyed> names = KeyedList(game.Find("noms"), "region");
    const Keyed* chosen = Choose(names, preferences.regionCodes);
    return chosen != nullptr ? std::optional<std::string>(chosen->text) : std::nullopt;
}

std::optional<std::string> DescriptionOf(const JsonValue& game, const MetadataPreferences& preferences)
{
    const std::vector<Keyed> texts = KeyedList(game.Find("synopsis"), "langue");
    const Keyed* chosen = Choose(texts, preferences.languages);
    return chosen != nullptr ? std::optional<std::string>(chosen->text) : std::nullopt;
}

std::optional<std::string> DateOf(const JsonValue& game, const MetadataPreferences& preferences)
{
    const std::vector<Keyed> dates = KeyedList(game.Find("dates"), "region");
    for (const std::string& code : preferences.regionCodes)
        for (const Keyed& entry : dates)
            if (entry.key == code)
                if (auto date = MetadataDate::ToGameListForm(entry.text))
                    return date;
    for (const Keyed& entry : dates)
        if (auto date = MetadataDate::ToGameListForm(entry.text))
            return date;
    return std::nullopt;
}

std::optional<float> RatingOf(const JsonValue& game)
{
    const std::string text = PlainText(game.Find("note"));
    if (text.empty())
        return std::nullopt;
    double value = 0;
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc() || end != text.data() + text.size() || !(value > 0))
        return std::nullopt;
    return static_cast<float>(std::min(1.0, value / 20.0));
}

// The name of an item of a genre or family list, by language.
std::string ItemName(const JsonValue& item, const MetadataPreferences& preferences)
{
    if (item.IsString())
        return MetadataTextCleaner::Clean(item.AsString());
    if (!item.IsObject())
        return {};
    const std::vector<Keyed> names = KeyedList(item.Find("noms"), "langue");
    if (const Keyed* chosen = Choose(names, preferences.languages))
        return chosen->text;
    for (const char* member : {"text", "nom", "nomgenre_txt", "nomfamille_txt"})
        if (std::string text = PlainText(item.Find(member)); !text.empty())
            return text;
    return {};
}

std::optional<std::string> NamesOf(const JsonValue* list, const MetadataPreferences& preferences)
{
    if (list == nullptr)
        return std::nullopt;
    std::vector<std::string> names;
    if (list->IsArray())
    {
        for (const JsonValue& item : list->Items())
        {
            std::string name = ItemName(item, preferences);
            if (!name.empty() && std::ranges::find(names, name) == names.end())
                names.push_back(std::move(name));
        }
    }
    else if (std::string name = ItemName(*list, preferences); !name.empty())
        names.push_back(std::move(name));
    if (names.empty())
        return std::nullopt;
    std::string joined;
    for (const std::string& name : names)
        joined += joined.empty() ? name : ", " + name;
    return joined;
}

std::optional<std::string> TextOrNone(const JsonValue* value)
{
    std::string text = PlainText(value);
    return text.empty() ? std::nullopt : std::optional<std::string>(std::move(text));
}

} // namespace

std::expected<MetadataText, Error> ScreenScraperTextParser::Parse(std::string_view json, const MetadataPreferences& preferences)
{
    const auto root = JsonParser::Parse(json);
    if (!root)
        return std::unexpected(Error("The stored ScreenScraper answer is not JSON"));
    return Parse(*root, preferences);
}

std::expected<MetadataText, Error> ScreenScraperTextParser::Parse(const JsonValue& root, const MetadataPreferences& preferences)
{
    const JsonValue* response = root.IsObject() ? root.Find("response") : nullptr;
    const JsonValue* game = response != nullptr && response->IsObject() ? response->Find("jeu") : nullptr;
    if (game == nullptr || !game->IsObject() || game->Members().empty())
        return std::unexpected(Error("The stored ScreenScraper answer has no game"));

    MetadataText text;
    text.name = NameOf(*game, preferences);
    text.description = DescriptionOf(*game, preferences);
    text.rating = RatingOf(*game);
    text.releaseDate = DateOf(*game, preferences);
    text.developer = TextOrNone(game->Find("developpeur"));
    text.publisher = TextOrNone(game->Find("editeur"));
    text.players = TextOrNone(game->Find("joueurs"));
    text.genre = NamesOf(game->Find("genres"), preferences);
    text.family = NamesOf(game->Find("familles"), preferences);
    return text;
}

} // namespace RetroManager
