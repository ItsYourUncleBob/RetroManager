#include "Import/ImportPlanner.h"

#include <algorithm>
#include <format>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "GameLists/GameListValues.h"
#include "Import/ImportMediaResolver.h"

namespace RetroManager
{

using GenericData::UniqueId;

namespace
{

std::string NormalizedDate(const std::string& text)
{
    const std::string normalized = GameListValues::NormalizeDate(text);
    return normalized.empty() ? text : normalized;
}

bool Contains(const std::vector<std::string>& list, std::string_view text)
{
    for (const std::string& item : list)
    {
        if (!item.empty() && text.find(item) != std::string_view::npos)
            return true;
    }
    return false;
}

// How an entry was matched to a game.
enum class MatchKey
{
    None,
    RomPath,
    ScreenScraperId,
    GameId,
    CheevosHash,
    Name
};

std::string_view MatchKeyText(MatchKey key)
{
    switch (key)
    {
    case MatchKey::RomPath: return "ROM path";
    case MatchKey::ScreenScraperId: return "ScreenScraper id";
    case MatchKey::GameId: return "game id";
    case MatchKey::CheevosHash: return "RetroAchievements hash";
    case MatchKey::Name: return "name";
    case MatchKey::None: break;
    }
    return "nothing";
}

// A game of a system while the plan is made: an existing one (snap) or one the plan creates.
struct GameState
{
    const ImportGameSnapshot* snap = nullptr;
    // The values it will have; empty for an existing game nobody touched.
    std::optional<ImportGameValues> working;
    bool claimed = false;
    int claimedBy = -1;
    bool isNew = false;
    std::string reason;

    const ImportGameValues& Values() const { return working ? *working : snap->values; }
    ImportGameValues& Work()
    {
        if (!working)
            working = snap->values;
        return *working;
    }
};

class SystemPlanner
{
public:
    SystemPlanner(const ImportSnapshot& snapshot, const ImportReadData& data, std::size_t systemIndex, ImportPlan& plan,
                  const std::vector<ImportRelinkAnswer>* relinks)
        : m_snapshot(snapshot), m_data(data), m_sys(systemIndex), m_system(snapshot.systems[systemIndex]), m_plan(plan), m_relinks(relinks)
    {
    }

    void Run();

private:
    const ImportSourceInfo& Source(std::size_t index) const { return m_snapshot.sources[index]; }
    const ImportListRead& List(std::size_t source) const { return m_data.lists[m_sys][source]; }
    void RunImport();
    void RunPrune();
    void RunUpdateMetadata();
    void RunGameIds();

    void Index(int stateIndex);
    MatchKey Match(const GameListEntry& entry, int& found) const;
    void Merge(const GameListEntry& entry, ImportGameValues& values, bool includePlayState) const;
    void ResolveMedia(ImportGameValues& values) const;
    int Create(const ImportEntry& item, std::size_t source, std::size_t counter);
    void Finish();

    const ImportSnapshot& m_snapshot;
    const ImportReadData& m_data;
    std::size_t m_sys;
    const ImportSystemSnapshot& m_system;
    ImportPlan& m_plan;
    const std::vector<ImportRelinkAnswer>* m_relinks;

    std::vector<GameState> m_states;
    std::unordered_map<std::string, int> m_byPath;
    std::unordered_map<std::int32_t, int> m_bySs;
    std::unordered_map<std::int32_t, int> m_byGameId;
    std::unordered_map<std::string, int> m_byCheevos;
    std::unordered_map<std::string, int> m_byName;
    std::size_t m_relinked = 0;
};

void SystemPlanner::Index(int stateIndex)
{
    const ImportGameValues& v = m_states[static_cast<std::size_t>(stateIndex)].Values();
    if (!v.romPath.empty())
        m_byPath[v.romPath] = stateIndex;
    if (ImportPlanner::IsUsableHash(v.cheevosHash))
        m_byCheevos[v.cheevosHash] = stateIndex;
    if (v.screenScraperId != 0)
        m_bySs[v.screenScraperId] = stateIndex;
    if (v.gameId != 0)
        m_byGameId[v.gameId] = stateIndex;
    const std::string key = ImportPlanner::NameKey(v.name.empty() ? v.romPath : v.name);
    if (!key.empty())
        m_byName[key] = stateIndex;
}

MatchKey SystemPlanner::Match(const GameListEntry& entry, int& found) const
{
    found = -1;
    if (auto it = m_byPath.find(entry.romPath); it != m_byPath.end())
    {
        found = it->second;
        return MatchKey::RomPath;
    }
    if (entry.screenScraperId != 0)
    {
        if (auto it = m_bySs.find(entry.screenScraperId); it != m_bySs.end())
        {
            found = it->second;
            return MatchKey::ScreenScraperId;
        }
    }
    if (entry.gameId != 0)
    {
        if (auto it = m_byGameId.find(entry.gameId); it != m_byGameId.end())
        {
            found = it->second;
            return MatchKey::GameId;
        }
    }
    if (ImportPlanner::IsUsableHash(entry.cheevosHash))
    {
        if (auto it = m_byCheevos.find(entry.cheevosHash); it != m_byCheevos.end())
        {
            found = it->second;
            return MatchKey::CheevosHash;
        }
    }
    const std::string key = ImportPlanner::NameKey(entry.name.empty() ? ImportMediaResolver::BaseName(entry.romPath) : entry.name);
    if (!key.empty())
    {
        if (auto it = m_byName.find(key); it != m_byName.end())
        {
            found = it->second;
            return MatchKey::Name;
        }
    }
    return MatchKey::None;
}

void SystemPlanner::Merge(const GameListEntry& e, ImportGameValues& v, bool includePlayState) const
{
    // Only what the entry has overwrites; a field the user typed or a scraper found (its origin is not the source) is left alone.
    auto text = [&v](const char* field, std::string& target, const std::string& value)
    {
        if (!value.empty() && !v.IsProtected(field))
            target = value;
    };
    auto number = [&v](const char* field, std::int32_t& target, std::int32_t value)
    {
        if (value != 0 && !v.IsProtected(field))
            target = value;
    };
    text("Name", v.name, e.name);
    text("Description", v.description, e.description);
    if (e.rating != 0.0f && !v.IsProtected("Rating"))
        v.rating = e.rating;
    text("ReleaseDate", v.releaseDate, e.releaseDate.empty() ? e.releaseDate : NormalizedDate(e.releaseDate));
    text("Developer", v.developer, e.developer);
    text("Publisher", v.publisher, e.publisher);
    text("Genre", v.genre, e.genre);
    number("GenreId", v.genreId, e.genreId);
    text("Players", v.players, e.players);
    text("Language", v.language, e.language);
    text("Region", v.region, e.region);
    text("PlayMode", v.playMode, e.playMode);
    text("Family", v.family, e.family);
    text("ArcadeSystemName", v.arcadeSystemName, e.arcadeSystemName);
    text("SortName", v.sortName, e.sortName);
    text("Tags", v.tags, e.tags);
    number("ScreenScraperId", v.screenScraperId, e.screenScraperId);
    number("GameId", v.gameId, e.gameId);
    text("Crc32", v.crc32, e.crc32);
    text("Md5", v.md5, e.md5);
    text("CheevosHash", v.cheevosHash, e.cheevosHash);
    number("CheevosId", v.cheevosId, e.cheevosId);
    text("MultiDisk", v.multiDisk, e.multiDisk);
    if (includePlayState)
    {
        // The state of the device: copied into a new game, never into an existing one (it would only ever accumulate).
        if (e.isFavorite)
            v.isFavorite = true;
        if (e.isHidden)
            v.isHidden = true;
        if (e.isKidGame)
            v.isKidGame = true;
        if (e.playCount != 0)
            v.playCount = e.playCount;
        if (!e.lastPlayed.empty())
            v.lastPlayed = NormalizedDate(e.lastPlayed);
        if (e.gameTime != 0)
            v.gameTime = e.gameTime;
    }
}

void SystemPlanner::ResolveMedia(ImportGameValues& v) const
{
    // The old UpdateGameMetaData: forget every media path and where it came from, then take, for each tag, the first source (in priority
    // order) that supplies a file for it.
    for (std::size_t i = 0; i < ImportMediaKinds::Count; ++i)
    {
        v.media[i].clear();
        v.sourceForMedia[i] = UniqueId();
    }
    v.customMedia.clear();
    std::unordered_set<std::string> filled;
    for (std::size_t r = 0; r < m_snapshot.sources.size(); ++r)
    {
        if (!Source(r).SuppliesMetaData())
            continue;
        const ImportListRead& list = List(r);
        if (!list.attempted)
            continue;
        const auto found = list.media.find(v.romPath);
        if (found == list.media.end())
            continue;
        for (const ImportMediaFile& file : found->second)
        {
            if (!filled.insert(file.tag).second)
                continue;
            if (const auto kind = ImportMediaKinds::IndexForTag(file.tag))
            {
                v.media[*kind] = file.path;
                v.sourceForMedia[*kind] = Source(r).id;
            }
            else
                v.customMedia[file.tag] = file.path;
        }
    }
}

int SystemPlanner::Create(const ImportEntry& item, std::size_t source, std::size_t counter)
{
    GameState state;
    state.isNew = true;
    state.claimed = true;
    state.claimedBy = static_cast<int>(source);
    state.working.emplace();
    ImportGameValues& v = *state.working;
    // The state of a new game starts from nothing; the rest comes from the entry.
    v.romPath = item.entry.romPath;
    v.name = item.entry.name;
    if (v.name.empty())
        v.name = ImportMediaResolver::BaseName(v.romPath);
    if (v.name.empty())
        v.name = std::format("Game_{}", counter);
    v.sourceForRom = Source(source).id;
    Merge(item.entry, v, true);
    ResolveMedia(v);
    state.reason = std::format("not in the project: no game matched ROM path '{}' or the entry's ids or name; listed by {}", v.romPath, Source(source).name);
    m_states.push_back(std::move(state));
    const int index = static_cast<int>(m_states.size()) - 1;
    Index(index);
    return index;
}

void SystemPlanner::RunImport()
{
    const bool importData = m_snapshot.kind == ImportCommandKind::ImportData;
    m_states.reserve(m_system.games.size() + 1024);
    for (const ImportGameSnapshot& game : m_system.games)
    {
        GameState state;
        state.snap = &game;
        m_states.push_back(std::move(state));
    }
    for (std::size_t i = 0; i < m_states.size(); ++i)
        Index(static_cast<int>(i));

    bool visited = false;
    std::size_t created = 0;
    for (std::size_t r = 0; r < m_snapshot.sources.size(); ++r)
    {
        const ImportSourceInfo& source = Source(r);
        if (!source.SuppliesGames())
            continue;
        const ImportListRead& list = List(r);
        if (!list.attempted || !list.opened || !list.found)
            continue;
        visited = true;
        if (list.scannedExtra != 0)
            m_plan.notes.push_back(std::format("{} / {}: {} ROM(s) from the game list, {} more found by scanning the folder", m_system.folderName, source.name,
                                               list.entries.size() - list.scannedExtra, list.scannedExtra));
        for (const ImportEntry& item : list.entries)
        {
            const GameListEntry& entry = item.entry;
            if (entry.romPath.empty() || Contains(m_snapshot.options.skipRomPathContaining, entry.romPath)
                || (!item.fromScan && m_snapshot.options.skipEntriesWithoutDescription && entry.description.empty()))
            {
                ++m_plan.skippedEntries;
                continue;
            }
            int found = -1;
            const MatchKey key = Match(entry, found);
            if (found >= 0)
            {
                GameState& state = m_states[static_cast<std::size_t>(found)];
                // The game was supplied by this very source earlier in this run and the entry only shares an id or a name with it: a second
                // game (a disc, a variant), not the same one.
                if (state.claimed && state.claimedBy == static_cast<int>(r) && key != MatchKey::RomPath)
                    found = -1;
                else if (state.claimed)
                {
                    ++m_plan.lowerPriorityEntries;
                    continue;
                }
            }
            if (found < 0)
            {
                Create(item, r, created++);
                continue;
            }
            ++m_plan.matched;
            if (!importData)
                continue; // Import New Games leaves existing games alone.
            GameState& state = m_states[static_cast<std::size_t>(found)];
            state.claimed = true;
            state.claimedBy = static_cast<int>(r);
            ImportGameValues& v = state.Work();
            if (v.romPath != entry.romPath)
            {
                m_byPath.erase(v.romPath);
                v.romPath = entry.romPath;
                m_byPath[v.romPath] = found;
                ++m_relinked;
            }
            v.sourceForRom = source.id;
            Merge(entry, v, false);
            ResolveMedia(v);
            state.reason = std::format("matched by {} in {}", MatchKeyText(key), source.name);
        }
    }

    if (!importData)
        return;

    // Games no source listed: maybe the ROM is there under another extension.
    if (visited && m_snapshot.options.relinkByBaseName)
    {
        std::vector<ImportRelinkQuery> queries;
        for (std::size_t i = 0; i < m_states.size(); ++i)
        {
            GameState& state = m_states[i];
            if (state.claimed || state.isNew || !state.snap->isIncluded || state.Values().romPath.empty())
                continue;
            queries.push_back(ImportRelinkQuery{state.snap->id, state.Values().romPath});
        }
        if (m_relinks == nullptr)
        {
            if (!queries.empty())
                m_plan.relinkQueries[m_sys] = std::move(queries);
        }
        else
        {
            for (const ImportRelinkAnswer& answer : *m_relinks)
            {
                for (GameState& state : m_states)
                {
                    if (state.claimed || state.isNew || state.snap->id != answer.gameId)
                        continue;
                    state.claimed = true;
                    state.claimedBy = static_cast<int>(answer.sourceIndex);
                    ImportGameValues& v = state.Work();
                    state.reason = std::format("ROM path {} -> {}: the file is there under another extension in {}", v.romPath, answer.romPath, Source(answer.sourceIndex).name);
                    v.romPath = answer.romPath;
                    v.sourceForRom = Source(answer.sourceIndex).id;
                    ResolveMedia(v);
                    ++m_relinked;
                    break;
                }
            }
        }
    }

    // Games still unclaimed are not in any qualifying source: exclude them (only in a system a source really has).
    if (visited)
    {
        for (const GameState& state : m_states)
        {
            if (state.claimed || state.isNew || !state.snap->isIncluded)
                continue;
            if (m_relinks == nullptr && !m_plan.relinkQueries[m_sys].empty())
                continue;
            m_plan.excludes.push_back(ImportGameExclude{m_sys, state.snap->id, state.Values().name, state.Values().romPath, "not present in any ROM source"});
        }
    }
    else if (std::any_of(m_snapshot.sources.begin(), m_snapshot.sources.end(), [](const ImportSourceInfo& s) { return s.SuppliesGames(); }))
        m_plan.notes.push_back(std::format("{}: no ROM source has this system, so its games were left as they are", m_system.folderName));
}

void SystemPlanner::RunPrune()
{
    std::unordered_set<std::string> known;
    bool foundAny = false;
    for (std::size_t r = 0; r < m_snapshot.sources.size(); ++r)
    {
        if (!Source(r).SuppliesGames())
            continue;
        const ImportListRead& list = List(r);
        if (!list.attempted || !list.opened || !list.found)
            continue;
        foundAny = true;
        for (const ImportEntry& item : list.entries)
            known.insert(item.entry.romPath);
    }
    if (!foundAny)
    {
        m_plan.notes.push_back(std::format("{}: no source has this system; nothing was pruned", m_system.folderName));
        return;
    }
    for (const ImportGameSnapshot& game : m_system.games)
    {
        if (!game.isIncluded || known.contains(game.values.romPath))
            continue;
        m_plan.excludes.push_back(ImportGameExclude{m_sys, game.id, game.values.name, game.values.romPath, "no ROM source lists this ROM path"});
    }
}

void SystemPlanner::RunUpdateMetadata()
{
    for (const ImportGameSnapshot& game : m_system.games)
    {
        if (!m_snapshot.onlySelectedGames && !game.isIncluded)
            continue;
        ++m_plan.gamesLooked;
        ImportGameValues values = game.values;
        ResolveMedia(values);
        std::vector<ImportPropertyChange> changes = ImportPlanner::Diff(game.values, values, m_snapshot.sources);
        if (changes.empty())
            continue;
        m_plan.updates.push_back(ImportGameUpdate{m_sys, game.id, game.values, std::move(values), std::move(changes), "media resolved again from the metadata sources"});
    }
}

void SystemPlanner::RunGameIds()
{
    // First source with an entry for the ROM path wins; only entries with an id count.
    std::unordered_map<std::string, std::int32_t> idByPath;
    for (std::size_t r = 0; r < m_snapshot.sources.size(); ++r)
    {
        const ImportListRead& list = List(r);
        if (!list.attempted || !list.opened || !list.hasGameList)
            continue;
        for (const ImportEntry& item : list.entries)
        {
            if (item.entry.gameId != 0)
                idByPath.emplace(item.entry.romPath, item.entry.gameId);
        }
    }
    std::unordered_set<std::string> used;
    for (const ImportGameSnapshot& game : m_system.games)
    {
        const auto found = idByPath.find(game.values.romPath);
        if (found == idByPath.end())
            continue;
        used.insert(game.values.romPath);
        if (game.values.gameId == found->second)
            continue;
        ImportGameValues values = game.values;
        values.gameId = found->second;
        std::vector<ImportPropertyChange> changes = ImportPlanner::Diff(game.values, values, m_snapshot.sources);
        m_plan.updates.push_back(ImportGameUpdate{m_sys, game.id, game.values, std::move(values), std::move(changes), "game id from the game list"});
        ++m_plan.idsSet;
    }
    for (const auto& [path, id] : idByPath)
    {
        if (!used.contains(path))
            ++m_plan.idsUnmatched;
    }
}

void SystemPlanner::Finish()
{
    m_plan.relinked += m_relinked;
    for (std::size_t i = 0; i < m_states.size(); ++i)
    {
        GameState& state = m_states[i];
        if (state.isNew)
        {
            m_plan.creates.push_back(ImportGameCreate{m_sys, std::move(*state.working), std::move(state.reason)});
            continue;
        }
        if (!state.working)
            continue;
        std::vector<ImportPropertyChange> changes = ImportPlanner::Diff(state.snap->values, *state.working, m_snapshot.sources);
        if (changes.empty())
            continue;
        m_plan.updates.push_back(ImportGameUpdate{m_sys, state.snap->id, state.snap->values, std::move(*state.working), std::move(changes), std::move(state.reason)});
    }
}

void SystemPlanner::Run()
{
    switch (m_snapshot.kind)
    {
    case ImportCommandKind::ImportData:
    case ImportCommandKind::ImportNewGames:
        RunImport();
        // Excludes were added during RunImport, in game order; creates and updates are collected here.
        Finish();
        break;
    case ImportCommandKind::PruneMissingGames: RunPrune(); break;
    case ImportCommandKind::UpdateMetadata: RunUpdateMetadata(); break;
    case ImportCommandKind::ImportGameIds: RunGameIds(); break;
    }
}

std::string SourceName(const std::vector<ImportSourceInfo>& sources, UniqueId id)
{
    if (id.IsNull())
        return {};
    for (const ImportSourceInfo& source : sources)
    {
        if (source.id == id)
            return source.name;
    }
    return id.ToString();
}

std::string CustomText(const std::map<std::string, std::string>& values)
{
    std::string text;
    for (const auto& [tag, path] : values)
    {
        if (!text.empty())
            text += "; ";
        text += tag + "=" + path;
    }
    return text;
}

} // namespace

std::string ImportPlanner::NameKey(std::string_view name)
{
    std::string key;
    bool space = false;
    for (const char c : name)
    {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v')
        {
            space = !key.empty();
            continue;
        }
        if (space)
            key += ' ';
        space = false;
        key += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return key;
}

bool ImportPlanner::IsUsableHash(std::string_view hash)
{
    return std::any_of(hash.begin(), hash.end(), [](char c) { return c != '0'; });
}

std::vector<ImportPropertyChange> ImportPlanner::Diff(const ImportGameValues& a, const ImportGameValues& b, const std::vector<ImportSourceInfo>& sources)
{
    std::vector<ImportPropertyChange> changes;
    auto text = [&changes](const char* property, const std::string& before, const std::string& after)
    {
        if (before != after)
            changes.push_back({property, before, after});
    };
    auto number = [&changes](const char* property, std::int32_t before, std::int32_t after)
    {
        if (before != after)
            changes.push_back({property, std::to_string(before), std::to_string(after)});
    };
    auto flag = [&changes](const char* property, bool before, bool after)
    {
        if (before != after)
            changes.push_back({property, before ? "true" : "false", after ? "true" : "false"});
    };
    text("Name", a.name, b.name);
    text("RomPath", a.romPath, b.romPath);
    text("Description", a.description, b.description);
    if (a.rating != b.rating)
        changes.push_back({"Rating", std::format("{}", a.rating), std::format("{}", b.rating)});
    text("ReleaseDate", a.releaseDate, b.releaseDate);
    text("Developer", a.developer, b.developer);
    text("Publisher", a.publisher, b.publisher);
    text("Genre", a.genre, b.genre);
    number("GenreId", a.genreId, b.genreId);
    text("Players", a.players, b.players);
    text("Language", a.language, b.language);
    text("Region", a.region, b.region);
    text("PlayMode", a.playMode, b.playMode);
    text("Family", a.family, b.family);
    text("ArcadeSystemName", a.arcadeSystemName, b.arcadeSystemName);
    text("SortName", a.sortName, b.sortName);
    text("Tags", a.tags, b.tags);
    number("ScreenScraperId", a.screenScraperId, b.screenScraperId);
    number("GameId", a.gameId, b.gameId);
    text("Crc32", a.crc32, b.crc32);
    text("Md5", a.md5, b.md5);
    text("Sha1", a.sha1, b.sha1);
    text("CheevosHash", a.cheevosHash, b.cheevosHash);
    number("CheevosId", a.cheevosId, b.cheevosId);
    flag("IsFavorite", a.isFavorite, b.isFavorite);
    flag("IsHidden", a.isHidden, b.isHidden);
    flag("IsKidGame", a.isKidGame, b.isKidGame);
    number("PlayCount", a.playCount, b.playCount);
    text("LastPlayed", a.lastPlayed, b.lastPlayed);
    number("GameTime", a.gameTime, b.gameTime);
    text("MultiDisk", a.multiDisk, b.multiDisk);
    for (std::size_t i = 0; i < ImportMediaKinds::Count; ++i)
    {
        if (a.media[i] != b.media[i])
            changes.push_back({ImportMediaKinds::PathProperty(i), a.media[i], b.media[i]});
        if (a.sourceForMedia[i] != b.sourceForMedia[i])
            changes.push_back({ImportMediaKinds::SourceProperty(i), SourceName(sources, a.sourceForMedia[i]), SourceName(sources, b.sourceForMedia[i])});
    }
    if (a.customMedia != b.customMedia)
        changes.push_back({"CustomMediaPaths", CustomText(a.customMedia), CustomText(b.customMedia)});
    if (a.sourceForRom != b.sourceForRom)
        changes.push_back({"SourceForRom", SourceName(sources, a.sourceForRom), SourceName(sources, b.sourceForRom)});
    return changes;
}

ImportPlan ImportPlanner::Plan(const ImportSnapshot& snapshot, const ImportReadData& data, const std::vector<std::vector<ImportRelinkAnswer>>* relinks)
{
    ImportPlan plan;
    plan.kind = snapshot.kind;
    plan.relinkQueries.resize(snapshot.systems.size());
    plan.problems = data.problems;
    if (snapshot.kind == ImportCommandKind::UpdateMetadata)
    {
        const bool any = std::any_of(snapshot.sources.begin(), snapshot.sources.end(), [](const ImportSourceInfo& s) { return s.SuppliesMetaData(); });
        if (!any)
        {
            plan.notes.push_back("no source has both UseInImport and UseForMetaData set, so no media can be resolved");
            return plan;
        }
    }
    else if (snapshot.kind != ImportCommandKind::ImportGameIds)
    {
        const bool any = std::any_of(snapshot.sources.begin(), snapshot.sources.end(), [](const ImportSourceInfo& s) { return s.SuppliesGames(); });
        if (!any)
        {
            plan.notes.push_back("no source has both UseInImport and UseForRoms set, so no games can be imported");
            return plan;
        }
    }
    for (std::size_t s = 0; s < snapshot.systems.size(); ++s)
    {
        static const std::vector<ImportRelinkAnswer> s_none;
        const std::vector<ImportRelinkAnswer>* answers = nullptr;
        if (relinks != nullptr)
            answers = s < relinks->size() ? &(*relinks)[s] : &s_none;
        SystemPlanner planner(snapshot, data, s, plan, answers);
        planner.Run();
        for (const ImportListRead& list : data.lists[s])
            plan.problems.insert(plan.problems.end(), list.problems.begin(), list.problems.end());
    }
    return plan;
}

} // namespace RetroManager
