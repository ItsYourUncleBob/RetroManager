#include "Views/RetroBulkClassifyModel.h"

#include <format>

#include "Application/GDEThumbnailCache.h"
#include "Data/Games/RetroGame.h"
#include "Rendering/GDEImageLoader.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Views/RetroMediaCellPainter.h"

namespace RetroManager
{

using namespace GenericData;

RetroBulkClassifyModel::RetroBulkClassifyModel(GDEThumbnailCache& thumbnails, MediaAvailability& availability)
    : m_thumbnails(thumbnails), m_availability(availability)
{
    m_thumbnails.Changed.Connect(this, &RetroBulkClassifyModel::OnThumbnailChanged);
}

RetroBulkClassifyModel::~RetroBulkClassifyModel() = default;

void RetroBulkClassifyModel::SetItems(std::vector<Item> items, const GDDocument* document)
{
    m_document = document;
    m_items = std::move(items);
    m_alternatives.assign(m_items.size(), -1);
    m_sizes.assign(m_items.size(), std::string());
    m_sizeKnown.assign(m_items.size(), false);
    m_asked = 0;
    Reset.Emit();
}

const RetroBulkClassifyModel::Item* RetroBulkClassifyModel::ItemAt(int item) const
{
    return item >= 0 && item < ItemCount() ? &m_items[static_cast<std::size_t>(item)] : nullptr;
}

int RetroBulkClassifyModel::ItemOfGame(const UniqueId& gameId) const
{
    for (std::size_t i = 0; i < m_items.size(); ++i)
        if (m_items[i].gameId == gameId)
            return static_cast<int>(i);
    return -1;
}

void RetroBulkClassifyModel::SetCellWidth(int width)
{
    if (width == m_cellWidth)
        return;
    m_cellWidth = width;
    Reset.Emit();
}

RetroMediaCellLook RetroBulkClassifyModel::Look(int item) const
{
    RetroMediaCellLook look;
    const Item* entry = ItemAt(item);
    if (entry == nullptr)
        return look;
    const MediaCell& cell = entry->cell;
    const std::size_t index = static_cast<std::size_t>(item);
    look.file = cell.file.empty() ? std::string() : cell.file.generic_string();
    look.line1 = cell.label;
    look.line2 = cell.sourceText;
    look.line2Warning = cell.IsMissing();
    if (cell.IsMissing())
        look.line3 = cell.priorityText;
    else
    {
        if (!m_sizeKnown[index])
        {
            m_sizeKnown[index] = true;
            const GDESize size = GDEImageLoader::NaturalSize(cell.file);
            if (size.width > 0.0f && size.height > 0.0f)
                m_sizes[index] = std::format("{} x {}", static_cast<int>(size.width), static_cast<int>(size.height));
        }
        look.line3 = m_sizes[index];
    }
    look.locked = cell.locked;
    look.configMismatch = !cell.fitsConfig;
    if (m_alternatives[index] < 0)
    {
        ++m_asked;
        bool any = false;
        const auto* game = m_document != nullptr ? dynamic_cast<const RetroGame*>(m_document->Find(entry->gameId)) : nullptr;
        if (const ResolvedSlot* slot = ScrapedSlotResolver::Find(entry->resolved, cell.slotId); game != nullptr && slot != nullptr)
            any = m_availability.ForGameSlot(*game, entry->resolved, *slot).any;
        m_alternatives[index] = any ? 1 : 0;
    }
    look.alternatives = m_alternatives[index] == 1;
    return look;
}

std::string RetroBulkClassifyModel::ToolTipOfItem(int item) const
{
    const Item* entry = ItemAt(item);
    return entry != nullptr ? entry->cell.toolTip : std::string();
}

std::string RetroBulkClassifyModel::ItemText(int item) const
{
    const Item* entry = ItemAt(item);
    return entry != nullptr ? entry->cell.label : std::string();
}

GDESize RetroBulkClassifyModel::CellSize() const
{
    return RetroMediaCellPainter::CellSize(static_cast<float>(m_cellWidth));
}

void RetroBulkClassifyModel::PaintItem(GDEPaintContext& context, int item, const GDERect& rect, GDEWidgetState state) const
{
    RetroMediaCellPainter::Paint(context, rect, state, m_thumbnails, Look(item));
}

void RetroBulkClassifyModel::OnThumbnailChanged(const std::string& key)
{
    (void)key;
    if (!m_items.empty())
        ItemsChanged.Emit(0, ItemCount());
}

} // namespace RetroManager
