#include "Scraper/Media/MediaCellBuilder.h"

#include "Data/RetroEnums.h"
#include "Data/Scraper/GameMediaSourceConfig.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystemMedia.h"

namespace RetroManager
{

std::string MediaCellBuilder::PriorityText(MediaPriority priority)
{
    switch (priority)
    {
    case MediaPriority::High:
        return "Priority: High";
    case MediaPriority::Medium:
        return "Priority: Medium";
    case MediaPriority::Low:
        return "Priority: Low";
    }
    return {};
}

std::vector<MediaCell> MediaCellBuilder::Build(const ResolvedSlots& resolved)
{
    std::vector<MediaCell> cells;
    cells.reserve(resolved.slots.size() + resolved.orphans.size());
    for (std::size_t i = 0; i < resolved.slots.size(); ++i)
    {
        const ResolvedSlot& slot = resolved.slots[i];
        MediaCell cell;
        cell.kind = slot.isSystemSlot ? MediaCell::Kind::SystemSlot : MediaCell::Kind::GameSlot;
        cell.index = i;
        cell.slotId = slot.slotId;
        if (slot.gameNode != nullptr)
            cell.nodeId = slot.gameNode->Id();
        else if (slot.systemNode != nullptr)
            cell.nodeId = slot.systemNode->Id();
        cell.label = slot.label;
        cell.resolved = slot.resolved;
        cell.file = slot.resolved ? slot.file : std::filesystem::path();
        cell.isMix = slot.isMix;
        if (slot.resolved)
            cell.fileKind = MediaKinds::OfFile(slot.file);
        else if (const auto* media = dynamic_cast<const GameMediaSourceConfig*>(slot.config); media != nullptr && !slot.isSystemSlot)
            cell.fileKind = MediaKinds::Of(media->MediaType());
        cell.locked = slot.gameNode != nullptr && slot.locked;
        cell.lockable = slot.gameNode != nullptr;
        cell.fitsConfig = slot.fitsConfig;
        if (slot.isMix && !slot.configClass.empty())
        {
            cell.toolTip = slot.slotName + " is a " + slot.configClass + ": ";
            if (slot.mixNames.empty())
                cell.toolTip += "not used by a mix.";
            else
            {
                cell.toolTip += "an input of ";
                for (std::size_t n = 0; n < slot.mixNames.size(); ++n)
                    cell.toolTip += (n == 0 ? "" : ", ") + slot.mixNames[n];
                cell.toolTip += ".";
            }
        }
        if (!slot.fitsConfig)
            cell.toolTip += std::string(cell.toolTip.empty() ? "" : " ") + "Does not match the configuration: " + slot.configMismatch + ". Scrape to replace or clear it.";
        if (slot.resolved)
            cell.sourceText = slot.sourceText;
        else
        {
            cell.sourceText = "Missing";
            if (!slot.isMix && !slot.isSystemSlot)
                cell.priorityText = PriorityText(slot.priority);
        }
        cells.push_back(std::move(cell));
    }
    for (std::size_t i = 0; i < resolved.orphans.size(); ++i)
    {
        const ResolvedOrphan& orphan = resolved.orphans[i];
        MediaCell cell;
        cell.kind = MediaCell::Kind::Orphan;
        cell.index = i;
        if (orphan.gameNode != nullptr)
            cell.nodeId = orphan.gameNode->Id();
        else if (orphan.systemNode != nullptr)
            cell.nodeId = orphan.systemNode->Id();
        cell.label = orphan.typeText + " (no slot)";
        cell.resolved = orphan.exists;
        if (orphan.gameNode != nullptr)
            cell.fileKind = MediaKinds::Of(orphan.gameNode->MediaType());
        cell.file = orphan.exists ? orphan.file : std::filesystem::path();
        cell.locked = orphan.gameNode != nullptr && orphan.locked;
        cell.lockable = orphan.gameNode != nullptr;
        cell.sourceText = orphan.exists ? orphan.sourceText : "Missing";
        cells.push_back(std::move(cell));
    }
    return cells;
}

} // namespace RetroManager
