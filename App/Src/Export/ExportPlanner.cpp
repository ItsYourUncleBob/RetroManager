#include "Export/ExportPlanner.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

#include "Export/ExportFileTimes.h"
#include "Export/ExportPathRules.h"
#include "Export/RomArtifacts.h"
#include "GameLists/GameListMerger.h"

namespace RetroManager
{

namespace
{

bool SameOrigin(const ExportOrigin& a, const ExportOrigin& b)
{
    return a.kind == b.kind && a.sourceId == b.sourceId && a.sharePath == b.sharePath && a.identity == b.identity;
}

// Where a file comes from, as a few words for a message.
std::string Describe(const ExportOrigin& origin)
{
    if (origin.kind == ExportOriginKind::Source)
        return origin.sourceName + ":" + origin.sharePath;
    return origin.sourceName + ":" + origin.identity;
}

// The same place as the record says. A source file counts by its size and time only (the same file of another source is the same bytes); a
// local file is the same only when it is the same file: another pick of a slot with the same size and time is another file; a composed
// picture is the same when its tag is.
bool SameIdentity(const ExportOrigin& recorded, const ExportOrigin& wanted)
{
    if (recorded.kind != wanted.kind)
        return false;
    return wanted.kind == ExportOriginKind::Source || recorded.identity == wanted.identity;
}

struct ByPath
{
    bool operator()(const ExportRunPlanItem& a, const ExportRunPlanItem& b) const { return a.path < b.path; }
};

class Planner
{
public:
    Planner(const ExportSnapshot& snapshot, const ExportWanted& wanted, const ExportManifest& manifest, const ExportDestinationView& view)
        : m_snapshot(snapshot), m_wanted(wanted), m_manifest(manifest), m_view(view), m_dest(snapshot.destination)
    {
        const ExportMode mode = snapshot.mode;
        const bool full = mode == ExportMode::Everything || mode == ExportMode::ChangesOnly;
        m_wantRoms = m_dest.exportRoms && full;
        m_wantMedia = m_dest.exportMedia && mode != ExportMode::GamelistsOnly;
        m_wantBios = m_dest.exportBios && full;
        m_wantGameLists = m_dest.exportRoms;
        m_trustManifest = mode == ExportMode::ChangesOnly;
    }

    ExportRunPlan Run()
    {
        const auto start = std::chrono::steady_clock::now();
        m_plan.mode = m_snapshot.mode;
        m_plan.root = m_dest.root;
        m_plan.destinationName = m_dest.name;
        m_plan.keepDeviceState = m_dest.keepDeviceState;
        m_plan.sources = m_snapshot.sources;
        m_plan.manifest = m_manifest;
        m_plan.problems = m_wanted.problems;
        m_plan.biosCounts = m_wanted.biosCounts;

        CollectWanted();
        PlanWanted();
        PlanRemovals();
        PlanGameLists();

        std::ranges::sort(m_plan.items, ByPath{});
        for (const ExportRunPlanItem& item : m_plan.items)
            Count(item);
        m_plan.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        return std::move(m_plan);
    }

private:
    bool RoleWanted(ExportFileRole role) const
    {
        switch (role)
        {
        case ExportFileRole::Rom:
        case ExportFileRole::Artifact:
        case ExportFileRole::Text:
            return m_wantRoms;
        case ExportFileRole::Media:
            return m_wantMedia;
        case ExportFileRole::Bios:
            return m_wantBios;
        case ExportFileRole::GameList:
        case ExportFileRole::Backup:
            return false;
        }
        return false;
    }

    // Whether an earlier export's file of this role may be removed in this mode.
    bool RoleInRemovalScope(ExportFileRole role) const
    {
        switch (m_snapshot.mode)
        {
        case ExportMode::Everything:
        case ExportMode::ChangesOnly:
            return role != ExportFileRole::GameList && role != ExportFileRole::Backup;
        case ExportMode::MetadataOnly:
            return role == ExportFileRole::Media;
        case ExportMode::GamelistsOnly:
            return false;
        }
        return false;
    }

    void AddProblem(ExportProblemKind kind, std::string path, std::string message)
    {
        ExportProblem problem;
        problem.kind = kind;
        problem.path = std::move(path);
        problem.message = std::move(message);
        m_plan.problems.push_back(std::move(problem));
    }

    void CollectWanted()
    {
        std::vector<const ExportWantedFile*> candidates;
        for (const ExportSystemWanted& system : m_wanted.systems)
        {
            for (const ExportWantedFile& file : system.files)
                candidates.push_back(&file);
        }
        for (const ExportWantedFile& file : m_wanted.extra)
            candidates.push_back(&file);
        for (const ExportWantedFile* file : candidates)
        {
            if (!RoleWanted(file->role))
                continue;
            const auto existing = m_files.find(file->path);
            if (existing != m_files.end())
            {
                // Two games that want the same file of the same source (a shared disc) are one file; anything else is a clash.
                if (!SameOrigin(existing->second->origin, file->origin))
                {
                    AddProblem(ExportProblemKind::DuplicateDestination, file->path,
                               std::format("wanted from '{}' and from '{}'; the first one is used", Describe(existing->second->origin), Describe(file->origin)));
                }
                continue;
            }
            const std::string key = ExportPathRules::CaseKey(file->path);
            const auto clash = m_caseKeys.find(key);
            if (clash != m_caseKeys.end())
            {
                AddProblem(ExportProblemKind::DuplicateDestination, file->path, std::format("differs only in case from '{}', which is also wanted; left out", clash->second));
                continue;
            }
            m_caseKeys.emplace(key, file->path);
            m_files.emplace(file->path, file);
        }
    }

    static bool SourceUnchanged(const ExportManifestFile& recorded, const ExportWantedFile& wanted)
    {
        if (recorded.origin.generated || !SameIdentity(recorded.origin, wanted.origin))
        return false;
    // A composed picture has no size or time to compare (the wanted size is an estimate): the same tag is the same picture.
    if (wanted.origin.kind == ExportOriginKind::Composed)
        return true;
    return recorded.origin.size == wanted.origin.size && ExportFileTimes::Match(recorded.origin.time, wanted.origin.time);
    }

    ExportRunPlanItem MakeItem(const ExportWantedFile& wanted, ExportAction action, std::string reason)
    {
        ExportRunPlanItem item;
        item.path = wanted.path;
        item.action = action;
        item.role = wanted.role;
        item.size = wanted.origin.size;
        item.sizeEstimated = wanted.sizeEstimated;
        if (action == ExportAction::Add || action == ExportAction::Replace)
            item.plan = wanted.plan;
        item.reason = std::move(reason);
        item.origin = wanted.origin;
        item.sourceIndex = wanted.sourceIndex;
        item.system = wanted.system;
        item.game = wanted.game;
        return item;
    }

    void PlanWanted()
    {
        m_plan.items.reserve(m_files.size());
        for (const auto& [path, wanted] : m_files)
        {
            const ExportManifestFile* recorded = m_manifest.Find(path);
            if (m_trustManifest && recorded != nullptr && SourceUnchanged(*recorded, *wanted))
            {
                Emit(MakeItem(*wanted, ExportAction::Keep, "unchanged (trusted from the manifest)"));
                continue;
            }
            const ExportDestinationFile found = m_view.Find(path);
            if (found.exists && found.isDirectory)
            {
                Emit(MakeItem(*wanted, ExportAction::Conflict, "a folder is in the way"));
                continue;
            }
            // A composed picture has nothing to compare a file with (its size is an estimate): it is never "identical to the source".
            const bool sameAsSource = found.exists && wanted->origin.kind != ExportOriginKind::Composed && found.size == wanted->origin.size &&
                                      ExportFileTimes::Match(found.time, wanted->origin.time);
            if (recorded == nullptr)
            {
                if (!found.exists)
                {
                    Emit(MakeItem(*wanted, ExportAction::Add, "new"));
                }
                else if (wanted->origin.kind == ExportOriginKind::Composed && m_manifest.IsPending(path))
                {
                    // An interrupted export was writing it (the file is written whole or not at all): it is composed again.
                    Emit(MakeItem(*wanted, ExportAction::Replace, "an export that was interrupted may have written it; composed again"));
                }
                else if (sameAsSource && m_manifest.IsPending(path))
                {
                    ExportRunPlanItem item = MakeItem(*wanted, ExportAction::Keep, "completed by an export that was interrupted");
                    item.adopt = true;
                    Emit(std::move(item));
                }
                else
                {
                    Emit(MakeItem(*wanted, ExportAction::Conflict, "already there and not written by RetroManager; left alone"));
                }
                continue;
            }
            if (!found.exists)
            {
                Emit(MakeItem(*wanted, ExportAction::Add, "missing at the destination"));
            }
            else if (found.size == recorded->size && ExportFileTimes::Match(found.time, recorded->time))
            {
                if (SourceUnchanged(*recorded, *wanted))
                    Emit(MakeItem(*wanted, ExportAction::Keep, "unchanged"));
                else
                {
                    const bool composed = wanted->origin.kind == ExportOriginKind::Composed && recorded->origin.kind == ExportOriginKind::Composed;
                    Emit(MakeItem(*wanted, ExportAction::Replace,
                                  composed ? "the mix or its pictures changed"
                                           : SameIdentity(recorded->origin, wanted->origin) ? "the source file changed" : "another file is published now"));
                }
            }
            else if (sameAsSource)
            {
                ExportRunPlanItem item = MakeItem(*wanted, ExportAction::Keep, "changed at the destination, now identical to the source");
                item.adopt = true;
                Emit(std::move(item));
            }
            else
            {
                Emit(MakeItem(*wanted, ExportAction::Conflict, "changed at the destination since it was written; left alone"));
            }
        }
    }

    void Emit(ExportRunPlanItem item)
    {
        m_actions.emplace(item.path, item.action);
        m_plan.items.push_back(std::move(item));
    }

    void PlanRemovals()
    {
        bool skippedForSource = false;
        for (const auto& [path, recorded] : m_manifest.Files())
        {
            if (!RoleInRemovalScope(recorded.role) || m_files.contains(path))
                continue;
            if (m_wanted.sourceFailure)
            {
                skippedForSource = true;
                continue;
            }
            ExportRunPlanItem item;
            item.path = path;
            item.role = recorded.role;
            item.size = recorded.size;
            item.system = recorded.system;
            item.game = recorded.game;
            if (item.game.empty())
                NameFromProject(item.path, item.system, item.game);
            const ExportDestinationFile found = m_view.Find(path);
            if (!found.exists)
            {
                item.action = ExportAction::Forget;
                item.reason = "no longer wanted and already gone";
                Retire(recorded);
            }
            else if (found.isDirectory || found.size != recorded.size || !ExportFileTimes::Match(found.time, recorded.time))
            {
                item.action = ExportAction::Forget;
                item.reason = "no longer wanted but changed since it was written; kept";
                AddProblem(ExportProblemKind::ChangedAtDestination, path, "written by RetroManager, no longer wanted, but changed since: kept, and no longer tracked");
                m_plan.problems.back().system = item.system;
                m_plan.problems.back().game = item.game;
            }
            else
            {
                item.action = ExportAction::Remove;
                item.reason = "no longer wanted";
                Retire(recorded);
            }
            Emit(std::move(item));
        }
        if (skippedForSource)
            AddProblem(ExportProblemKind::SourceUnavailable, {}, "files of earlier exports were not removed because a source could not be read");
    }

    // A record without a game (an older manifest): the project's games that are not exported are asked by the path of their ROM. Only a
    // game's own ROM is named; anything else stays without a name rather than get a wrong one.
    void NameFromProject(const std::string& path, std::string& system, std::string& game)
    {
        if (!m_notExportedBuilt)
        {
            m_notExportedBuilt = true;
            m_notExported.reserve(m_snapshot.notExported.size());
            for (const ExportKnownGame& known : m_snapshot.notExported)
                m_notExported.emplace(ExportPathRules::CaseKey("roms/" + known.system + "/" + known.romPath), &known);
        }
        const auto found = m_notExported.find(ExportPathRules::CaseKey(path));
        if (found == m_notExported.end())
            return;
        game = found->second->name;
        if (system.empty())
            system = found->second->system;
    }

    // Notes a file of the manifest that is going away (or is gone), for the game list of its system.
    void Retire(const ExportManifestFile& file)
    {
        const std::optional<std::string> rest = ExportPathRules::RelativeTo(file.path, "roms");
        if (!rest)
            return;
        const std::size_t slash = rest->find('/');
        if (slash == std::string::npos)
            return;
        Retired& retired = m_retired[rest->substr(0, slash)];
        const std::string inSystem = rest->substr(slash + 1);
        retired.all.insert(inSystem);
        if (file.role == ExportFileRole::Rom)
            retired.roms.insert(inSystem);
    }

    // True when the file is at the destination after the plan runs.
    bool WillExist(const std::string& path) const
    {
        const auto planned = m_actions.find(path);
        if (planned != m_actions.end())
        {
            return planned->second == ExportAction::Add || planned->second == ExportAction::Replace || planned->second == ExportAction::Keep || planned->second == ExportAction::Conflict;
        }
        return m_view.Find(path).exists;
    }

    std::string BackupPathFor(const std::string& listPath) const
    {
        for (int number = 1; number <= 50; ++number)
        {
            const std::string candidate = number == 1 ? listPath + ".retromanager.bak" : std::format("{}.retromanager.bak{}", listPath, number);
            const ExportManifestFile* recorded = m_manifest.Find(candidate);
            if (recorded != nullptr || !m_view.Find(candidate).exists)
                return candidate;
        }
        return {};
    }

    void PlanGameLists()
    {
        if (!m_wantGameLists)
            return;
        std::vector<std::string> folders;
        std::set<std::string> known;
        for (const ExportSystemSnapshot& system : m_snapshot.systems)
        {
            folders.push_back(system.folderName);
            known.insert(system.folderName);
        }
        // Systems that an earlier export wrote and that the project no longer exports: their entries are removed from the list.
        std::set<std::string> retiredSystems;
        for (const auto& [path, recorded] : m_manifest.Files())
        {
            const std::optional<std::string> rest = ExportPathRules::RelativeTo(path, "roms");
            const std::size_t slash = rest ? rest->find('/') : std::string::npos;
            if (slash != std::string::npos && !known.contains(rest->substr(0, slash)))
                retiredSystems.insert(rest->substr(0, slash));
        }
        folders.insert(folders.end(), retiredSystems.begin(), retiredSystems.end());

        for (std::size_t i = 0; i < folders.size(); ++i)
        {
            const bool inProject = i < m_snapshot.systems.size();
            PlanGameList(folders[i], inProject ? &m_snapshot.systems[i] : nullptr, inProject ? &m_wanted.systems[i] : nullptr);
        }
    }

    void PlanGameList(const std::string& folder, const ExportSystemSnapshot* system, const ExportSystemWanted* gathered)
    {
        const std::string path = "roms/" + folder + "/gamelist.xml";
        const std::expected<std::optional<std::string>, GenericData::Error> existing = m_view.ReadText(path);
        if (!existing)
        {
            ExportProblem problem;
            problem.kind = ExportProblemKind::GameListUnreadable;
            problem.system = folder;
            problem.path = path;
            problem.message = "the game list that is there cannot be read (" + existing.error().ToString() + "); it was not changed";
            problem.isFailure = true;
            m_plan.problems.push_back(std::move(problem));
            return;
        }
        GameListMergeInput input;
        input.hasExisting = existing->has_value();
        if (input.hasExisting)
            input.existingText = **existing;
        input.keepDeviceState = m_dest.keepDeviceState;
        input.writeMedia = m_dest.exportMedia;
        const auto retired = m_retired.find(folder);
        if (retired != m_retired.end())
        {
            input.retiredRomFiles = retired->second.roms;
            input.retiredFiles = retired->second.all;
        }
        if (system != nullptr)
        {
            for (std::size_t i = 0; i < system->games.size(); ++i)
            {
                const ExportGameSnapshot& game = system->games[i];
                const ExportGameWanted& found = gathered->games[i];
                const std::string romClean = RomPathBelow(found.romPath);
                // An entry for a game whose ROM is nowhere would only point at nothing.
                if (!found.romFound && (romClean.empty() || !m_view.Find("roms/" + folder + "/" + romClean).exists))
                    continue;
                GameListMergeGame item;
                item.values = &game.values;
                item.makeFavorite = game.makeFavorite;
                item.makeKidGame = game.makeKidGame;
                item.path = found.romPath;
                for (const auto& [tag, mediaPath] : found.media)
                {
                    if (WillExist("roms/" + folder + "/" + RomPathBelow(mediaPath)))
                        item.media.emplace_back(tag, mediaPath);
                }
                input.games.push_back(std::move(item));
            }
        }
        if (!input.hasExisting && input.games.empty())
            return;
        std::expected<GameListMergeResult, GenericData::Error> merged = GameListMerger::Merge(input);
        if (!merged)
        {
            ExportProblem problem;
            problem.kind = ExportProblemKind::GameListUnreadable;
            problem.system = folder;
            problem.path = path;
            problem.message = "the game list that is there is not well-formed (" + merged.error().ToString() + "); it was not changed";
            problem.isFailure = true;
            m_plan.problems.push_back(std::move(problem));
            return;
        }
        ExportGameListWork work;
        work.system = folder;
        work.path = path;
        work.entriesAdded = merged->added;
        work.entriesUpdated = merged->updated;
        work.entriesRemoved = merged->removed;
        if (input.hasExisting && input.existingText == merged->text)
        {
            work.action = ExportAction::Keep;
        }
        else
        {
            work.action = input.hasExisting ? ExportAction::Replace : ExportAction::Add;
            work.text = std::move(merged->text);
            if (input.hasExisting)
            {
                work.backupPath = BackupPathFor(path);
                const ExportDestinationFile found = m_view.Find(path);
                work.existingSize = found.size;
                work.existingTime = found.time;
            }
        }
        m_plan.gameLists.push_back(std::move(work));
    }

    static std::string RomPathBelow(const std::string& gameListPath)
    {
        std::string_view text = gameListPath;
        while (!text.empty() && (text.front() == '/' || text.front() == '\\'))
            text.remove_prefix(1);
        return ExportPathRules::CleanRelative(text, true).value_or(std::string());
    }

    void CountCopy(const ExportRunPlanItem& item)
    {
        m_plan.bytesToCopy += item.size;
        if (item.sizeEstimated)
        {
            ++m_plan.composedToCopy;
            m_plan.bytesEstimated += item.size;
        }
    }

    void Count(const ExportRunPlanItem& item)
    {
        switch (item.action)
        {
        case ExportAction::Add:
            ++m_plan.added;
            CountCopy(item);
            break;
        case ExportAction::Replace:
            ++m_plan.replaced;
            CountCopy(item);
            break;
        case ExportAction::Keep:
            ++m_plan.kept;
            break;
        case ExportAction::Remove:
            ++m_plan.removed;
            m_plan.bytesToRemove += item.size;
            break;
        case ExportAction::Forget:
            ++m_plan.forgotten;
            break;
        case ExportAction::Conflict:
            ++m_plan.conflicts;
            AddProblem(ExportProblemKind::Conflict, item.path, item.reason);
            break;
        }
    }

    struct Retired
    {
        std::set<std::string> roms;
        std::set<std::string> all;
    };

    const ExportSnapshot& m_snapshot;
    const ExportWanted& m_wanted;
    const ExportManifest& m_manifest;
    const ExportDestinationView& m_view;
    const ExportDestinationSettings& m_dest;
    ExportRunPlan m_plan;
    bool m_wantRoms = true;
    bool m_wantMedia = true;
    bool m_wantBios = true;
    bool m_wantGameLists = true;
    bool m_trustManifest = false;
    std::map<std::string, const ExportWantedFile*> m_files;
    std::unordered_map<std::string, std::string> m_caseKeys;
    std::unordered_map<std::string, ExportAction> m_actions;
    std::map<std::string, Retired> m_retired;
    bool m_notExportedBuilt = false;
    std::unordered_map<std::string, const ExportKnownGame*> m_notExported;
};

} // namespace

ExportRunPlan ExportPlanner::Plan(const ExportSnapshot& snapshot, const ExportWanted& wanted, const ExportManifest& manifest, const ExportDestinationView& view)
{
    return Planner(snapshot, wanted, manifest, view).Run();
}

} // namespace RetroManager
