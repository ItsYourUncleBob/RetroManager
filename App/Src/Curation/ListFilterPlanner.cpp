#include "Curation/ListFilterPlanner.h"

#include <algorithm>
#include <limits>
#include <unordered_map>

#include "GameNames/GameTitleKey.h"
#include "GameNames/GameTitleMatcher.h"
#include "GameNames/TitleTags.h"
#include "GameNames/TitleText.h"

namespace RetroManager
{

namespace
{

constexpr std::uint32_t None = std::numeric_limits<std::uint32_t>::max();

// A list entry or a game, ready to be compared: its title key and the LaunchBox ids it names.
struct Record
{
    GameTitleKey key;
    std::vector<std::int32_t> ids;
};

struct Candidate : Record
{
    // How the ROM ranks by region (0 is the best region of the project's RegionPriority) and whether a tag says it is a beta, prototype or demo.
    std::size_t regionRank = 0;
    bool preRelease = false;
    std::string title;
};

// One entry and one game that may be assigned to each other.
struct Pair
{
    float score = 0.0f;
    std::uint32_t entry = 0;
    std::uint32_t candidate = 0;
    std::size_t regionRank = 0;
    bool preRelease = false;
    bool byLaunchBox = false;

    // The order the pairs are taken in: best score, then the earlier list entry, then the better ROM.
    bool operator<(const Pair& other) const
    {
        if (score != other.score)
            return score > other.score;
        if (entry != other.entry)
            return entry < other.entry;
        if (regionRank != other.regionRank)
            return regionRank < other.regionRank;
        if (preRelease != other.preRelease)
            return !preRelease;
        return candidate < other.candidate;
    }
};

// The file name of a ROM path without folders and the last extension.
std::string RomBaseName(const std::string& romPath)
{
    const std::size_t slash = romPath.find_last_of("/\\");
    std::string name = slash == std::string::npos ? romPath : romPath.substr(slash + 1);
    const std::size_t dot = name.rfind('.');
    if (dot != std::string::npos && dot != 0)
        name.erase(dot);
    return name;
}

bool SameIgnoringCase(const std::string& a, const std::string& b)
{
    return TitleText::Lower(a) == TitleText::Lower(b);
}

void SortUnique(std::vector<std::int32_t>& ids)
{
    std::ranges::sort(ids);
    ids.erase(std::ranges::unique(ids).begin(), ids.end());
}

bool Shares(const std::vector<std::int32_t>& a, const std::vector<std::int32_t>& b)
{
    // Both are sorted.
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < a.size() && j < b.size())
    {
        if (a[i] == b[j])
            return true;
        if (a[i] < b[j])
            ++i;
        else
            ++j;
    }
    return false;
}

bool IsCancelled(const std::atomic<bool>* cancel)
{
    return cancel != nullptr && cancel->load();
}

// Adds the games not seen for this entry yet to `near`.
void AddNear(const std::vector<std::uint32_t>& found, std::uint32_t entry, std::vector<std::uint32_t>& seen, std::vector<std::uint32_t>& near)
{
    for (const std::uint32_t j : found)
    {
        if (seen[j] != entry)
        {
            seen[j] = entry;
            near.push_back(j);
        }
    }
}

} // namespace

ListFilterPlan ListFilterPlanner::Plan(const ListFilterSnapshot& snapshot, const ListFile& list, const LaunchBoxNameIndex* index, const std::atomic<bool>* cancel)
{
    ListFilterPlan plan;
    ListFilterResult& result = plan.counts;
    result.systemName = snapshot.systemName;
    result.encoding = list.encoding;
    result.listEntries = list.entries.size();
    result.duplicateLines = list.duplicateLines;
    result.commentLines = list.commentLines;
    result.gamesLooked = snapshot.games.size();
    result.leftAlone = snapshot.leftAlone;
    result.maxGamesToKeep = static_cast<std::size_t>(std::max(0, snapshot.maxGamesToKeep));
    const bool useIds = index != nullptr && !snapshot.platforms.empty();
    result.launchBoxUsed = useIds;
    result.launchBoxGames = index != nullptr ? index->GameCount() : 0;

    // 1. The keys. Every title is parsed once.
    std::vector<Record> entries(list.entries.size());
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        Record& record = entries[i];
        const std::vector<std::string>& aliases = list.entries[i].aliases;
        if (useIds)
        {
            for (const std::string& alias : aliases)
            {
                const std::vector<std::int32_t> found = index->ResolveIds(snapshot.platforms, alias);
                record.ids.insert(record.ids.end(), found.begin(), found.end());
            }
            SortUnique(record.ids);
        }
        record.key.AddTitles(aliases);
        if (useIds)
            record.key.AddTitles(index->AliasNames(snapshot.platforms, record.ids));
        if ((i & 63) == 0 && IsCancelled(cancel))
        {
            plan.cancelled = true;
            return plan;
        }
    }
    std::vector<Candidate> candidates(snapshot.games.size());
    for (std::size_t j = 0; j < candidates.size(); ++j)
    {
        const ListFilterGameInfo& game = snapshot.games[j];
        Candidate& candidate = candidates[j];
        const std::string romBase = RomBaseName(game.romPath);
        candidate.title = game.name.empty() ? romBase : game.name;
        if (useIds)
        {
            const std::vector<std::int32_t> found = index->ResolveIds(snapshot.platforms, candidate.title, snapshot.isArcade ? std::string_view(romBase) : std::string_view());
            candidate.ids = found;
            SortUnique(candidate.ids);
        }
        if (!game.name.empty())
            candidate.key.AddTitle(game.name);
        if (!romBase.empty() && !SameIgnoringCase(romBase, game.name))
            candidate.key.AddTitle(romBase);
        if (!game.identifiedName.empty() && !SameIgnoringCase(game.identifiedName, game.name))
            candidate.key.AddTitle(game.identifiedName);
        if (useIds)
            candidate.key.AddTitles(index->AliasNames(snapshot.platforms, candidate.ids));
        std::vector<RegionEnum> regions = TitleTags::ParseRegionCodes(game.region);
        for (const std::string* text : {&game.name, &romBase, &game.identifiedName})
        {
            const TitleTagInfo tags = TitleTags::Parse(*text);
            regions.insert(regions.end(), tags.regions.begin(), tags.regions.end());
            candidate.preRelease = candidate.preRelease || tags.preRelease;
        }
        candidate.regionRank = TitleTags::RegionRank(regions, snapshot.regionPriority);
        if ((j & 63) == 0 && IsCancelled(cancel))
        {
            plan.cancelled = true;
            return plan;
        }
    }

    // 2. Which games an entry can match at all: those that share a word of its title or a LaunchBox id.
    std::unordered_map<std::string, std::vector<std::uint32_t>> byToken;
    std::unordered_map<std::int32_t, std::vector<std::uint32_t>> byId;
    for (std::uint32_t j = 0; j < candidates.size(); ++j)
    {
        for (const std::string& token : candidates[j].key.IdentityTokens())
            byToken[token].push_back(j);
        for (const std::int32_t id : candidates[j].ids)
            byId[id].push_back(j);
    }
    std::vector<Pair> pairs;
    std::vector<std::uint32_t> seen(candidates.size(), None);
    std::vector<std::uint32_t> near;
    for (std::uint32_t i = 0; i < entries.size(); ++i)
    {
        const Record& entry = entries[i];
        near.clear();
        for (const std::string& token : entry.key.IdentityTokens())
        {
            const auto found = byToken.find(token);
            if (found != byToken.end())
                AddNear(found->second, i, seen, near);
        }
        for (const std::int32_t id : entry.ids)
        {
            const auto found = byId.find(id);
            if (found != byId.end())
                AddNear(found->second, i, seen, near);
        }
        for (const std::uint32_t j : near)
        {
            const Candidate& candidate = candidates[j];
            Pair pair;
            pair.entry = i;
            pair.candidate = j;
            pair.regionRank = candidate.regionRank;
            pair.preRelease = candidate.preRelease;
            if (!entry.ids.empty() && !candidate.ids.empty() && Shares(entry.ids, candidate.ids))
            {
                pair.byLaunchBox = true;
                pair.score = 1.0f;
            }
            else
            {
                pair.score = GameTitleMatcher::Score(entry.key, candidate.key);
                if (pair.score < GameTitleMatcher::MatchThreshold)
                    continue;
            }
            pairs.push_back(pair);
        }
        if ((i & 63) == 0 && IsCancelled(cancel))
        {
            plan.cancelled = true;
            return plan;
        }
    }

    // 3. The assignment: best pair first, each entry and each game once.
    std::sort(pairs.begin(), pairs.end());
    std::vector<std::uint32_t> gameOfEntry(entries.size(), None);
    std::vector<Pair> assigned(entries.size());
    std::vector<bool> gameTaken(candidates.size(), false);
    for (const Pair& pair : pairs)
    {
        if (gameOfEntry[pair.entry] != None || gameTaken[pair.candidate])
            continue;
        gameOfEntry[pair.entry] = pair.candidate;
        gameTaken[pair.candidate] = true;
        assigned[pair.entry] = pair;
    }

    // 4. The ranks, in list order, and what each game ends as.
    std::vector<std::int32_t> rankOfGame(candidates.size(), -1);
    std::int32_t rank = 0;
    for (std::uint32_t i = 0; i < entries.size(); ++i)
    {
        const std::string& text = list.entries[i].text;
        if (gameOfEntry[i] == None)
        {
            result.unmatched.push_back(text);
            continue;
        }
        rankOfGame[gameOfEntry[i]] = rank;
        ++result.matched;
        if (assigned[i].byLaunchBox)
            ++result.matchedByLaunchBox;
        else
        {
            ++result.matchedByTitle;
            if (assigned[i].score < GameTitleMatcher::LowConfidenceBelow)
            {
                ListFilterMatch match;
                match.listTitle = text;
                match.gameName = candidates[gameOfEntry[i]].title;
                match.score = assigned[i].score;
                match.rank = rank;
                result.lowConfidence.push_back(std::move(match));
            }
        }
        if (result.maxGamesToKeep != 0 && static_cast<std::size_t>(rank) >= result.maxGamesToKeep)
            ++result.cutByLimit;
        ++rank;
    }
    for (std::size_t j = 0; j < snapshot.games.size(); ++j)
    {
        const ListFilterGameInfo& game = snapshot.games[j];
        const std::int32_t ranking = rankOfGame[j];
        const bool include = ranking >= 0 && (result.maxGamesToKeep == 0 || static_cast<std::size_t>(ranking) < result.maxGamesToKeep);
        ++(include ? result.included : result.excluded);
        if (game.isIncluded != include || game.ourRanking != ranking)
            plan.changes.push_back(ListFilterChange{game.id, include, ranking});
    }
    return plan;
}

} // namespace RetroManager
