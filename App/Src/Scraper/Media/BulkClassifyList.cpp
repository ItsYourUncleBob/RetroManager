#include "Scraper/Media/BulkClassifyList.h"

#include <algorithm>
#include <set>

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Scraper/GameMediaSourceConfig.h"
#include "Scraper/Media/MediaCellBuilder.h"
#include "Scraper/Media/MediaKinds.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

void Collect(const GDItem& item, const std::set<UniqueId>& wanted, std::vector<const RetroGame*>& games)
{
    for (const auto& child : item.Children())
    {
        if (const auto* game = dynamic_cast<const RetroGame*>(child.get()))
        {
            if (wanted.contains(game->Id()))
                games.push_back(game);
        }
        else
            Collect(*child, wanted, games);
    }
}

} // namespace

std::vector<const RetroGame*> BulkClassifyList::GamesFor(const GDDocument& document, const std::vector<GDObject*>& selection)
{
    std::set<UniqueId> wanted;
    for (const GDObject* object : selection)
    {
        if (const auto* system = dynamic_cast<const RetroSystem*>(object))
        {
            for (const auto& child : system->Children())
                if (const auto* game = dynamic_cast<const RetroGame*>(child.get()); game != nullptr && game->IsEffectivelyIncluded())
                    wanted.insert(game->Id());
        }
        else if (const auto* game = dynamic_cast<const RetroGame*>(object))
            wanted.insert(game->Id());
    }
    std::vector<const RetroGame*> games;
    if (!wanted.empty() && document.Root() != nullptr)
        Collect(*document.Root(), wanted, games);
    return games;
}

std::vector<BulkClassifySlot> BulkClassifyList::SlotsFor(ScrapedSlotResolver& resolver, const std::vector<const RetroGame*>& games)
{
    struct Found
    {
        UniqueId id;
        std::string name;
        std::string owner;
    };
    std::vector<Found> found;
    std::set<UniqueId> seenSystems;
    for (const RetroGame* game : games)
    {
        const auto* system = dynamic_cast<const RetroSystem*>(game->Owner());
        if (system != nullptr && !seenSystems.insert(system->Id()).second)
            continue;
        const ResolvedSlots resolved = resolver.ResolveGame(*game, false);
        for (const ResolvedSlot& slot : resolved.slots)
        {
            if (slot.isMix)
                continue;
            // A video or a manual is not classified by looking at it.
            if (const auto* media = dynamic_cast<const GameMediaSourceConfig*>(slot.config); media != nullptr && !MediaKinds::IsPicture(media->MediaType()))
                continue;
            if (std::none_of(found.begin(), found.end(), [&](const Found& f) { return f.id == slot.slotId; }))
                found.push_back({slot.slotId, slot.slotName, slot.ownerName});
        }
    }
    std::vector<BulkClassifySlot> slots;
    for (const Found& entry : found)
    {
        const auto same = std::count_if(found.begin(), found.end(), [&](const Found& f) { return f.name == entry.name; });
        slots.push_back({entry.id, same > 1 && !entry.owner.empty() ? entry.name + " [" + entry.owner + "]" : entry.name});
    }
    return slots;
}

std::vector<UniqueId> BulkClassifyList::Filter(ScrapedSlotResolver& resolver, MediaAvailability* availability, const std::vector<const RetroGame*>& games,
                                               const UniqueId& slotId, BulkClassifyFilter filter)
{
    std::vector<UniqueId> ids;
    for (const RetroGame* game : games)
    {
        // The alternatives need the types of the slot's chain, which only a full resolution has.
        const bool full = filter == BulkClassifyFilter::HasAlternatives && availability != nullptr;
        const ResolvedSlots resolved = resolver.ResolveGame(*game, full);
        const ResolvedSlot* slot = ScrapedSlotResolver::Find(resolved, slotId);
        if (slot == nullptr || slot->isMix)
            continue;
        bool keep = true;
        switch (filter)
        {
        case BulkClassifyFilter::All:
            break;
        case BulkClassifyFilter::Missing:
            keep = !slot->resolved;
            break;
        case BulkClassifyFilter::HasAlternatives:
            keep = availability != nullptr ? availability->ForGameSlot(*game, resolved, *slot).any : slot->hasAlternativesFlag;
            break;
        case BulkClassifyFilter::NotLocked:
            keep = !slot->locked;
            break;
        }
        if (keep)
            ids.push_back(game->Id());
    }
    return ids;
}

bool BulkClassifyList::CellFor(const ResolvedSlots& resolved, const RetroGame& game, const UniqueId& slotId, MediaCell& cell)
{
    const ResolvedSlot* slot = ScrapedSlotResolver::Find(resolved, slotId);
    if (slot == nullptr)
        return false;
    const std::vector<MediaCell> cells = MediaCellBuilder::Build(resolved);
    const std::size_t index = static_cast<std::size_t>(slot - resolved.slots.data());
    if (index >= cells.size())
        return false;
    cell = cells[index];
    // "Box > Clear Logo" becomes "Game Name > Clear Logo"; a slot that its own type filled is the game's name alone.
    const std::size_t arrow = cell.label.find(" > ");
    std::string suffix;
    if (arrow != std::string::npos)
    {
        suffix = cell.label.substr(arrow);
        const std::size_t owner = suffix.find(" [");
        if (owner != std::string::npos)
            suffix.erase(owner);
    }
    cell.label = std::string(game.Name()) + suffix;
    return true;
}

const char* BulkClassifyList::FilterName(BulkClassifyFilter filter)
{
    switch (filter)
    {
    case BulkClassifyFilter::All:
        return "All";
    case BulkClassifyFilter::Missing:
        return "Missing";
    case BulkClassifyFilter::HasAlternatives:
        return "Has Alternatives";
    case BulkClassifyFilter::NotLocked:
        return "Not Locked";
    }
    return "All";
}

} // namespace RetroManager
