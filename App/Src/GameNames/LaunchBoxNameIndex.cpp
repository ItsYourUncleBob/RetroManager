#include "GameNames/LaunchBoxNameIndex.h"

#include <algorithm>

#include "GameNames/GameTitleMatcher.h"
#include "GameNames/TitleText.h"

namespace RetroManager
{

namespace
{

// The priority of a key's claim: a game's own name beats an alternate name.
constexpr int NamePriority = 3;
constexpr int AlternatePriority = 2;

std::string_view Trim(std::string_view text)
{
    while (!text.empty() && TitleText::IsSpace(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && TitleText::IsSpace(text.back()))
        text.remove_suffix(1);
    return text;
}

// ", The" style article at the end.
std::string_view StripTrailingArticle(std::string_view text)
{
    const std::size_t comma = text.rfind(',');
    if (comma == std::string_view::npos)
        return text;
    const std::string rest = TitleText::Lower(Trim(text.substr(comma + 1)));
    for (const char* article : {"the", "a", "an", "le", "la", "los", "las", "el", "die", "der", "das"})
    {
        if (rest == article)
            return text.substr(0, comma);
    }
    return text;
}

std::vector<std::string_view> SplitAlternates(std::string_view text)
{
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    std::size_t i = 0;
    while (i < text.size())
    {
        if (!TitleText::IsSpace(text[i]))
        {
            ++i;
            continue;
        }
        std::size_t run = i;
        while (run < text.size() && TitleText::IsSpace(text[run]))
            ++run;
        if (run + 1 < text.size() && (text[run] == '/' || text[run] == '|') && TitleText::IsSpace(text[run + 1]))
        {
            std::size_t end = run + 1;
            while (end < text.size() && TitleText::IsSpace(text[end]))
                ++end;
            if (i > start)
                parts.push_back(text.substr(start, i - start));
            start = end;
            i = end;
        }
        else
            i = run;
    }
    if (start < text.size())
        parts.push_back(text.substr(start));
    return parts;
}

bool IsTooAmbiguous(const std::string& key, const std::vector<std::int32_t>& ids)
{
    const std::string_view name = std::string_view(key).substr(key.find('|') + 1);
    if (name.size() < 4 || ids.size() > 3)
        return true;
    for (const std::string& word : TitleText::SplitWords(name))
    {
        if (!GameTitleMatcher::IsNoiseToken(word))
            return false;
    }
    return true;
}

} // namespace

std::uint32_t LaunchBoxNameIndex::PlatformIndex(const std::string& platform)
{
    const auto found = m_platformIndex.find(platform);
    if (found != m_platformIndex.end())
        return found->second;
    const auto index = static_cast<std::uint32_t>(m_platforms.size());
    m_platforms.push_back(platform);
    m_platformIndex.emplace(platform, index);
    return index;
}

std::int64_t LaunchBoxNameIndex::FindPlatform(const std::string& platform) const
{
    const auto found = m_platformIndex.find(platform);
    return found == m_platformIndex.end() ? -1 : static_cast<std::int64_t>(found->second);
}

std::string LaunchBoxNameIndex::Key(std::uint32_t platform, std::string_view normalisedName)
{
    std::string key = std::to_string(platform);
    key += '|';
    key += normalisedName;
    return key;
}

void LaunchBoxNameIndex::Claim(const std::string& key, int priority, std::int32_t id)
{
    int& existing = m_priority.try_emplace(key, -1).first->second;
    if (priority > existing)
    {
        existing = priority;
        m_nameToIds[key] = {id};
    }
    else if (priority == existing)
    {
        std::vector<std::int32_t>& ids = m_nameToIds[key];
        if (std::ranges::find(ids, id) == ids.end())
            ids.push_back(id);
    }
}

void LaunchBoxNameIndex::AddGame(std::int32_t id, std::string name, const std::string& platform)
{
    const std::uint32_t platformIndex = PlatformIndex(platform);
    Claim(Key(platformIndex, TitleText::NormalizeName(name)), NamePriority, id);
    m_games[id] = Game{std::move(name), platformIndex};
}

void LaunchBoxNameIndex::AddAlternateName(std::int32_t id, std::string name)
{
    const auto game = m_games.find(id);
    if (game == m_games.end())
        return; // an alternate name of a game LaunchBox lists no platform for
    Claim(Key(game->second.platform, TitleText::NormalizeName(name)), AlternatePriority, id);
}

void LaunchBoxNameIndex::AddArcadeFile(std::string romName, std::string gameName)
{
    m_romToGameName[TitleText::Lower(romName)] = std::move(gameName);
}

void LaunchBoxNameIndex::Finish()
{
    // Keys that would make nonsense matches: a name of fewer than four characters, one with no word that is not a noise word, one that more
    // than three games share.
    for (auto it = m_nameToIds.begin(); it != m_nameToIds.end();)
    {
        if (IsTooAmbiguous(it->first, it->second))
            it = m_nameToIds.erase(it);
        else
            ++it;
    }
    m_priority.clear();
    m_idToAliases.clear();
    m_idToAliases.reserve(m_games.size());
    for (const auto& [key, ids] : m_nameToIds)
    {
        const std::string name = key.substr(key.find('|') + 1);
        for (const std::int32_t id : ids)
        {
            std::vector<std::string>& aliases = m_idToAliases[id];
            if (std::ranges::find(aliases, name) == aliases.end())
                aliases.push_back(name);
        }
    }
    // Hash map order is not stable: sort so that results (and so the matching) are the same on every run.
    for (auto& [id, aliases] : m_idToAliases)
        std::ranges::sort(aliases);
}

std::vector<std::int32_t> LaunchBoxNameIndex::ResolveIds(const std::vector<std::string>& platforms, std::string_view title, std::string_view arcadeRomName) const
{
    if (!arcadeRomName.empty())
    {
        const auto rom = m_romToGameName.find(TitleText::Lower(arcadeRomName));
        if (rom != m_romToGameName.end() && !rom->second.empty())
        {
            std::vector<std::int32_t> ids = ResolveIds(platforms, rom->second);
            if (!ids.empty())
                return ids;
        }
    }
    for (const std::string_view alternate : SplitAlternates(StripTrailingArticle(title)))
    {
        const std::string name = TitleText::NormalizeName(alternate);
        if (name.empty())
            continue;
        std::vector<std::int32_t> ids;
        for (const std::string& platform : platforms)
        {
            const std::int64_t index = FindPlatform(platform);
            if (index < 0)
                continue;
            const auto found = m_nameToIds.find(Key(static_cast<std::uint32_t>(index), name));
            if (found == m_nameToIds.end())
                continue;
            for (const std::int32_t id : found->second)
            {
                if (std::ranges::find(ids, id) == ids.end())
                    ids.push_back(id);
            }
        }
        if (!ids.empty())
            return ids;
    }
    return {};
}

std::vector<std::string> LaunchBoxNameIndex::AliasNames(const std::vector<std::string>& platforms, const std::vector<std::int32_t>& ids) const
{
    std::vector<std::string> result;
    for (const std::int32_t id : ids)
    {
        const auto game = m_games.find(id);
        if (game == m_games.end() || std::ranges::find(platforms, m_platforms[game->second.platform]) == platforms.end())
            continue;
        const auto aliases = m_idToAliases.find(id);
        if (aliases == m_idToAliases.end())
            continue;
        for (const std::string& alias : aliases->second)
        {
            if (std::ranges::find(result, alias) == result.end())
                result.push_back(alias);
        }
    }
    return result;
}

std::string LaunchBoxNameIndex::GameName(std::int32_t id) const
{
    const auto game = m_games.find(id);
    return game == m_games.end() ? std::string() : game->second.name;
}

std::string LaunchBoxNameIndex::PlatformName(std::int32_t id) const
{
    const auto game = m_games.find(id);
    return game == m_games.end() ? std::string() : m_platforms[game->second.platform];
}

} // namespace RetroManager
