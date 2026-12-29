#include "Scraper/Metadata/LaunchBoxTextSource.h"

#include <algorithm>
#include <string>

#include "Scraper/Metadata/MetadataDate.h"
#include "Scraper/Metadata/MetadataTextCleaner.h"

namespace RetroManager
{

namespace
{

std::optional<std::string> CleanOrNone(std::string_view text)
{
    std::string cleaned = MetadataTextCleaner::Clean(text);
    return cleaned.empty() ? std::nullopt : std::optional<std::string>(std::move(cleaned));
}

// "Action;Platform" as "Action, Platform": each name trimmed, empty ones and repeats dropped.
std::optional<std::string> GenreList(std::string_view genres)
{
    std::vector<std::string> names;
    std::size_t start = 0;
    while (start <= genres.size())
    {
        std::size_t end = genres.find(';', start);
        if (end == std::string_view::npos)
            end = genres.size();
        std::string name = MetadataTextCleaner::Clean(genres.substr(start, end - start));
        if (!name.empty() && std::ranges::find(names, name) == names.end())
            names.push_back(std::move(name));
        start = end + 1;
    }
    if (names.empty())
        return std::nullopt;
    std::string joined;
    for (const std::string& name : names)
        joined += joined.empty() ? name : ", " + name;
    return joined;
}

} // namespace

LaunchBoxTextSource::LaunchBoxTextSource(const LaunchBoxResolver& resolver, std::shared_ptr<const LaunchBoxTextIndex> text)
    : m_resolver(resolver), m_text(std::move(text))
{
}

MetadataText LaunchBoxTextSource::FromEntry(const LaunchBoxTextIndex::Entry& entry)
{
    MetadataText text;
    text.name = CleanOrNone(entry.name);
    text.description = CleanOrNone(entry.overview);
    if (entry.communityRating > 0.0f)
        text.rating = std::min(1.0f, entry.communityRating / 5.0f);
    text.releaseDate = MetadataDate::ToGameListForm(entry.releaseDate);
    text.developer = CleanOrNone(entry.developer);
    text.publisher = CleanOrNone(entry.publisher);
    text.genre = GenreList(entry.genres);
    if (entry.maxPlayers > 0)
        text.players = std::to_string(entry.maxPlayers);
    return text;
}

std::optional<MetadataText> LaunchBoxTextSource::FindById(std::int32_t databaseId) const
{
    LaunchBoxTextIndex::Entry entry;
    if (databaseId == 0 || m_text == nullptr || !m_text->Find(databaseId, entry))
        return std::nullopt;
    return FromEntry(entry);
}

std::optional<MetadataText> LaunchBoxTextSource::Find(const LaunchBoxRequest& request) const
{
    return FindById(m_resolver.FindDatabaseId(request));
}

} // namespace RetroManager
