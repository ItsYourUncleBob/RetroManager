#include "Curation/BulkPlanner.h"

#include <algorithm>
#include <format>
#include <string>
#include <unordered_set>

#include "Curation/BulkCommandNames.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "StringUtil.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

// The games of one system that a request names, in system order.
struct Scope
{
    const RetroSystem* system = nullptr;
    std::vector<const RetroGame*> games;
};

bool ContainsNoCase(const std::string& text, const std::string& lowerWord)
{
    return !lowerWord.empty() && StringUtil::ToLowerUnicode(text).find(lowerWord) != std::string::npos;
}

std::vector<Scope> CollectScopes(const GDDocument& document, const BulkRequest& request, bool wholeSystemsOnly)
{
    std::vector<Scope> scopes;
    std::unordered_set<std::uint64_t> seenSystems;
    auto addSystem = [&](const RetroSystem& system) -> Scope&
    {
        scopes.push_back(Scope{&system, {}});
        seenSystems.insert(system.Id().Bits());
        return scopes.back();
    };
    for (const UniqueId& id : request.systems)
    {
        const auto* system = dynamic_cast<const RetroSystem*>(document.Find(id));
        if (system == nullptr || seenSystems.contains(system->Id().Bits()))
            continue;
        Scope& scope = addSystem(*system);
        for (const auto& child : system->Children())
        {
            if (const auto* game = dynamic_cast<const RetroGame*>(child.get()))
                scope.games.push_back(game);
        }
    }
    if (wholeSystemsOnly)
        return scopes;
    // Single games: the ones in a system taken as a whole are already counted; a game that is not in a system is left alone.
    const std::unordered_set<std::uint64_t> wholeSystems = seenSystems;
    std::unordered_set<std::uint64_t> seenGames;
    for (const UniqueId& id : request.games)
    {
        const auto* game = dynamic_cast<const RetroGame*>(document.Find(id));
        if (game == nullptr || !seenGames.insert(game->Id().Bits()).second)
            continue;
        const auto* system = dynamic_cast<const RetroSystem*>(game->Owner());
        if (system == nullptr || wholeSystems.contains(system->Id().Bits()))
            continue;
        auto found = std::ranges::find_if(scopes, [&](const Scope& s) { return s.system == system; });
        Scope& scope = found != scopes.end() ? *found : addSystem(*system);
        scope.games.push_back(game);
    }
    return scopes;
}

struct OrderKey
{
    const GDItem* item = nullptr;
    std::string lower;
    const std::string* name = nullptr;
    std::int32_t ranking = -1;
};

bool AlphaLess(const OrderKey& a, const OrderKey& b)
{
    if (a.lower != b.lower)
        return a.lower < b.lower;
    return *a.name < *b.name;
}

} // namespace

BulkPlan BulkPlanner::Plan(const GDDocument& document, const BulkRequest& request)
{
    BulkPlan plan;
    plan.kind = request.kind;
    const BulkCommandKind kind = request.kind;
    const bool ordering = BulkCommandNames::IsOrdering(kind);
    const std::vector<Scope> scopes = CollectScopes(document, request, ordering);

    std::vector<std::string> keep;
    for (const std::string& word : request.options.keepCompanies)
    {
        const std::string trimmed = std::string(StringUtil::Trim(word));
        if (!trimmed.empty())
            keep.push_back(StringUtil::ToLowerUnicode(trimmed));
    }

    for (const Scope& scope : scopes)
    {
        ++plan.systemsLooked;
        const std::string& systemName = scope.system->Name();
        if (ordering)
        {
            std::vector<OrderKey> keys;
            keys.reserve(scope.games.size());
            bool anyRanked = false;
            for (const RetroGame* game : scope.games)
            {
                keys.push_back(OrderKey{game, StringUtil::ToLowerUnicode(game->Name()), &game->Name(), game->OurRanking()});
                anyRanked = anyRanked || game->OurRanking() >= 0;
            }
            plan.gamesLooked += keys.size();
            if (kind == BulkCommandKind::OrderByRanking && !anyRanked)
            {
                plan.lines.push_back(std::format("{}: no game has a ranking; not reordered", systemName));
                continue;
            }
            if (kind == BulkCommandKind::OrderByRanking)
            {
                std::ranges::sort(keys,
                                  [](const OrderKey& a, const OrderKey& b)
                                  {
                                      const std::int64_t rankA = a.ranking < 0 ? INT64_MAX : a.ranking;
                                      const std::int64_t rankB = b.ranking < 0 ? INT64_MAX : b.ranking;
                                      return rankA != rankB ? rankA < rankB : AlphaLess(a, b);
                                  });
            }
            else
                std::ranges::sort(keys, AlphaLess);
            // The whole child order: the games' slots take the sorted games, other children stay where they are.
            BulkReorder reorder;
            reorder.system = scope.system->Id();
            bool differs = false;
            std::size_t next = 0;
            const auto& children = scope.system->Children();
            reorder.order.reserve(children.size());
            for (const auto& child : children)
            {
                const GDItem* placed = child.get();
                if (dynamic_cast<const RetroGame*>(child.get()) != nullptr)
                    placed = keys[next++].item;
                differs = differs || placed != child.get();
                reorder.order.push_back(placed->Id());
            }
            if (differs)
            {
                plan.lines.push_back(std::format("{}: {} games ordered", systemName, keys.size()));
                plan.reorders.push_back(std::move(reorder));
            }
            else
                plan.lines.push_back(std::format("{}: already in order", systemName));
            continue;
        }

        std::size_t changed = 0;
        std::size_t unchanged = 0;
        std::size_t protectedGames = 0;
        std::size_t keptIncluded = 0;
        for (const RetroGame* game : scope.games)
        {
            ++plan.gamesLooked;
            switch (kind)
            {
            case BulkCommandKind::IncludeAll:
            case BulkCommandKind::ExcludeAll:
            {
                const bool value = kind == BulkCommandKind::IncludeAll;
                if (game->IsIncluded() != value)
                {
                    plan.changes.push_back({game->Id(), BulkProperty::IsIncluded, value});
                    ++changed;
                }
                else
                    ++unchanged;
                break;
            }
            case BulkCommandKind::ExcludeLowRated:
            {
                if (!game->IsIncluded())
                    break;
                const float rating = game->Rating();
                const bool unrated = rating <= 0.0f;
                const bool low = unrated ? request.options.excludeUnrated : rating < request.options.lowRatedBelow;
                bool keepForCompany = false;
                if (low)
                {
                    for (const std::string& word : keep)
                        keepForCompany = keepForCompany || ContainsNoCase(game->Developer(), word) || ContainsNoCase(game->Publisher(), word);
                }
                if (low && !keepForCompany)
                {
                    plan.changes.push_back({game->Id(), BulkProperty::IsIncluded, false});
                    ++changed;
                }
                else
                {
                    ++keptIncluded;
                    if (low)
                        ++protectedGames;
                }
                break;
            }
            case BulkCommandKind::ClearFavorites:
            case BulkCommandKind::CopyFavorites:
            {
                const bool value = kind == BulkCommandKind::CopyFavorites && game->IsFavorite();
                if (game->MakeFavorite() != value)
                {
                    plan.changes.push_back({game->Id(), BulkProperty::MakeFavorite, value});
                    ++changed;
                }
                else
                    ++unchanged;
                break;
            }
            case BulkCommandKind::ClearKidGames:
            case BulkCommandKind::CopyKidGames:
            {
                const bool value = kind == BulkCommandKind::CopyKidGames && game->IsKidGame();
                if (game->MakeKidGame() != value)
                {
                    plan.changes.push_back({game->Id(), BulkProperty::MakeKidGame, value});
                    ++changed;
                }
                else
                    ++unchanged;
                break;
            }
            case BulkCommandKind::OrderAlphabetically:
            case BulkCommandKind::OrderByRanking:
                break;
            }
        }
        switch (kind)
        {
        case BulkCommandKind::IncludeAll:
            plan.lines.push_back(std::format("{}: {} included, {} already included", systemName, changed, unchanged));
            break;
        case BulkCommandKind::ExcludeAll:
            plan.lines.push_back(std::format("{}: {} excluded, {} already excluded", systemName, changed, unchanged));
            break;
        case BulkCommandKind::ExcludeLowRated:
            plan.lines.push_back(protectedGames == 0 ? std::format("{}: {} excluded, {} kept", systemName, changed, keptIncluded)
                                                     : std::format("{}: {} excluded, {} kept ({} low rated but by a company in the keep list)", systemName, changed,
                                                                   keptIncluded, protectedGames));
            break;
        case BulkCommandKind::ClearFavorites:
        case BulkCommandKind::ClearKidGames:
            plan.lines.push_back(std::format("{}: {} cleared, {} not set", systemName, changed, unchanged));
            break;
        case BulkCommandKind::CopyFavorites:
        case BulkCommandKind::CopyKidGames:
            plan.lines.push_back(std::format("{}: {} changed, {} already equal", systemName, changed, unchanged));
            break;
        case BulkCommandKind::OrderAlphabetically:
        case BulkCommandKind::OrderByRanking:
            break;
        }
    }
    return plan;
}

} // namespace RetroManager
