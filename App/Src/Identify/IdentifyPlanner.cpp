#include "Identify/IdentifyPlanner.h"

#include <unordered_map>

#include "Identify/IdentifyGameKeys.h"
#include "Import/ImportPlanner.h"
#include "Import/RomScanner.h"

namespace RetroManager
{

namespace
{

bool IsProtectedOrigin(const std::optional<MetadataOrigin>& origin)
{
    return origin.has_value() && (*origin == MetadataOrigin::User || *origin == MetadataOrigin::Scraped ||
                                *origin == MetadataOrigin::ScrapedScreenScraper || *origin == MetadataOrigin::ScrapedLaunchBox);
}

} // namespace

bool IdentifyPlanner::Beats(const IdentifyHit& a, const IdentifyHit& b)
{
    if (a.group != b.group)
        return a.group < b.group;
    if (a.kind != b.kind)
        return a.kind < b.kind;
    return a.fileIndex < b.fileIndex;
}

std::string IdentifyPlanner::NameOf(const IdentifyHit& hit)
{
    if (hit.kind == IdentifyHit::Kind::SetName && !hit.description.empty())
        return hit.description;
    return hit.entryName;
}

bool IdentifyPlanner::NamesAgree(const IdentifyGameInfo& game, const IdentifyGameKeys& keys, const IdentifyHit& hit)
{
    const std::string entry = ImportPlanner::NameKey(hit.entryName);
    const std::string rom = hit.romName.empty() ? std::string() : ImportPlanner::NameKey(RomScanner::DefaultNameOfRomPath(hit.romName));
    for (const std::string* ours : {&keys.defaultName, &game.name})
    {
        if (ours->empty())
            continue;
        const std::string key = ImportPlanner::NameKey(*ours);
        if (!key.empty() && (key == entry || key == rom))
            return true;
    }
    return false;
}

IdentifyPlan IdentifyPlanner::Plan(const IdentifySnapshot& snapshot, const IdentifyHits& hits, const std::atomic<bool>* cancel)
{
    IdentifyPlan plan;
    plan.systems.resize(snapshot.systems.size());
    for (std::size_t i = 0; i < snapshot.systems.size(); ++i)
        plan.systems[i].system = snapshot.systems[i].folderName;
    // The names the games end with, per system, to find games that share one.
    std::vector<std::unordered_map<std::string, std::size_t>> finalNames(snapshot.systems.size());
    // The system of each change, in step with plan.changes.
    std::vector<std::size_t> changeSystem;

    std::size_t counter = 0;
    for (const IdentifyGameInfo& game : snapshot.games)
    {
        if ((++counter & 0x3FFu) == 0 && cancel != nullptr && cancel->load())
        {
            plan.cancelled = true;
            return plan;
        }
        IdentifySystemSummary& summary = plan.systems[game.system];
        ++summary.games;
        ++plan.gamesLooked;
        const bool arcade = snapshot.systems[game.system].isArcade;
        const IdentifyGameKeys keys = IdentifyGameKeys::Of(game);
        const bool checkable = arcade ? !keys.setName.empty() : keys.HasHashes();
        std::string finalName = game.name;
        if (!checkable)
        {
            ++summary.withoutHashes;
            ++plan.withoutHashes;
            ++finalNames[game.system][finalName];
            continue;
        }

        const IdentifyHit* best = nullptr;
        if (arcade)
            best = hits.SetName(keys.setName);
        else
        {
            const IdentifyHit* candidates[3] = {keys.sha1.empty() ? nullptr : hits.Sha1(keys.sha1), keys.md5.empty() ? nullptr : hits.Md5(keys.md5), nullptr};
            if (!keys.crc32.empty())
            {
                if (const std::vector<IdentifyHit>* list = hits.Crc32(keys.crc32))
                {
                    for (const IdentifyHit& hit : *list)
                    {
                        if (NamesAgree(game, keys, hit) && (candidates[2] == nullptr || Beats(hit, *candidates[2])))
                            candidates[2] = &hit;
                    }
                }
            }
            for (const IdentifyHit* candidate : candidates)
            {
                if (candidate != nullptr && (best == nullptr || Beats(*candidate, *best)))
                    best = candidate;
            }
        }

        IdentifyChange change;
        change.gameId = game.id;
        if (best == nullptr)
        {
            ++summary.unknown;
            ++plan.unknown;
            change.status = DumpStatus::Unknown;
        }
        else
        {
            ++summary.known;
            ++plan.known;
            change.status = DumpStatus::Known;
            change.identifiedName = NameOf(*best);
            change.identifiedBy = best->datName;
            const bool differs = !change.identifiedName.empty() && game.name != change.identifiedName;
            const bool ours = game.nameOrigin == MetadataOrigin::Identified && game.name == game.identifiedName;
            const bool isDefault = !keys.defaultName.empty() && game.name == keys.defaultName;
            if (differs && !IsProtectedOrigin(game.nameOrigin) && (isDefault || ours))
            {
                change.rename = true;
                change.oldName = game.name;
                change.newName = change.identifiedName;
                finalName = change.newName;
                ++summary.renamed;
                ++plan.renamed;
            }
            else if (differs && IsProtectedOrigin(game.nameOrigin))
                ++plan.namesKept;
        }
        ++finalNames[game.system][finalName];
        const bool same = game.dumpStatus == change.status && game.identifiedName == change.identifiedName && game.identifiedBy == change.identifiedBy;
        if (!same || change.rename)
        {
            plan.changes.push_back(std::move(change));
            changeSystem.push_back(game.system);
        }
    }
    for (std::size_t i = 0; i < plan.changes.size(); ++i)
    {
        const IdentifyChange& change = plan.changes[i];
        if (change.rename && finalNames[changeSystem[i]][change.newName] > 1)
            ++plan.duplicateNames;
    }
    return plan;
}

} // namespace RetroManager
