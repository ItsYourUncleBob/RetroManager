#include "Scraper/Scrape/ScrapeCacheNames.h"

#include <algorithm>

#include "GameNames/TitleText.h"

namespace RetroManager
{

namespace
{

std::string Squeezed(std::string_view text)
{
    std::string result;
    bool pendingSpace = false;
    for (const char c : text)
    {
        if (TitleText::IsSpace(c))
        {
            pendingSpace = !result.empty();
            continue;
        }
        if (pendingSpace)
            result.push_back(' ');
        pendingSpace = false;
        result.push_back(c);
    }
    return result;
}

} // namespace

std::string ScrapeCacheNames::KeyOf(std::string_view name)
{
    const std::string key = TitleText::NormalizeName(TitleText::RemoveBrackets(name));
    // NormalizeName leaves single spaces between words; an all-separator title has no letters or digits.
    return Squeezed(key);
}

void ScrapeCacheNames::Add(std::string_view systemId, std::string_view name, std::size_t mediaRecords)
{
    if (name.empty())
        return;
    SystemNames& system = m_systems[std::string(systemId)];
    const auto [it, inserted] = system.exact.try_emplace(std::string(name), 0);
    it->second += mediaRecords;
    if (!inserted)
        return;
    const std::string key = KeyOf(name);
    if (!key.empty())
        system.byKey[key].push_back(std::string(name));
}

ScrapeCacheNames ScrapeCacheNames::Build(const RetroSystemTable& table, const MediaCacheStore& media, ScreenScraperCacheStore& shards)
{
    ScrapeCacheNames names;
    for (const auto& [id, record] : media.Records())
    {
        if (record.isSystemMedia || record.gameName.text.empty())
            continue;
        const RetroSystemInfo* info = table.FindByCacheId(record.platform);
        if (info == nullptr)
            continue;
        names.Add(info->id, record.gameName.text, 1);
    }
    for (const RetroSystemInfo& info : table.Systems())
    {
        const auto shard = shards.Shard(info.id);
        if (!shard)
            continue;
        for (const ScreenScraperCacheGame& entry : (*shard)->Entries())
            names.Add(info.id, entry.gameName.text, 0);
    }
    return names;
}

std::string ScrapeCacheNames::Choose(std::string_view systemId, std::string_view gameName, bool isArcade) const
{
    const auto system = m_systems.find(std::string(systemId));
    if (system == m_systems.end() || gameName.empty())
        return std::string(gameName);
    const SystemNames& names = system->second;
    if (names.exact.contains(std::string(gameName)))
        return std::string(gameName);
    if (isArcade)
        return std::string(gameName);
    const std::string key = KeyOf(gameName);
    if (key.empty())
        return std::string(gameName);
    const auto found = names.byKey.find(key);
    if (found == names.byKey.end() || found->second.empty())
        return std::string(gameName);
    if (found->second.size() == 1)
        return found->second.front();

    // Several: the name without its tags (ignoring case) first, then the most media records, then alphabetical.
    const std::string stripped = TitleText::Lower(Squeezed(TitleText::RemoveBrackets(gameName)));
    std::vector<std::string> candidates = found->second;
    std::vector<std::string> equal;
    for (const std::string& candidate : candidates)
        if (TitleText::Lower(Squeezed(candidate)) == stripped)
            equal.push_back(candidate);
    if (!equal.empty())
        candidates = std::move(equal);
    return *std::min_element(candidates.begin(), candidates.end(), [&](const std::string& a, const std::string& b) {
        const std::size_t countA = names.exact.at(a);
        const std::size_t countB = names.exact.at(b);
        if (countA != countB)
            return countA > countB;
        return a < b;
    });
}

bool ScrapeCacheNames::Has(std::string_view systemId, std::string_view name) const
{
    const auto system = m_systems.find(std::string(systemId));
    return system != m_systems.end() && system->second.exact.contains(std::string(name));
}

std::size_t ScrapeCacheNames::NameCount() const
{
    std::size_t count = 0;
    for (const auto& [id, names] : m_systems)
        count += names.exact.size();
    return count;
}

} // namespace RetroManager
