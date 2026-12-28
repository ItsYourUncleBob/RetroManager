#include "Views/RetroPixelcadeReviewModel.h"

#include <cmath>
#include <format>

#include "Application/GDEThumbnailCache.h"
#include "Views/RetroMediaCellPainter.h"

namespace RetroManager
{

using namespace GenericData;

RetroPixelcadeReviewModel::RetroPixelcadeReviewModel(GDEThumbnailCache& thumbnails) : m_thumbnails(thumbnails)
{
    m_thumbnails.Changed.Connect(this, &RetroPixelcadeReviewModel::OnThumbnailChanged);
}

RetroPixelcadeReviewModel::~RetroPixelcadeReviewModel() = default;

void RetroPixelcadeReviewModel::SetItems(std::vector<Item> items)
{
    m_items = std::move(items);
    Reset.Emit();
}

const RetroPixelcadeReviewModel::Item* RetroPixelcadeReviewModel::ItemAt(int item) const
{
    return item >= 0 && item < ItemCount() ? &m_items[static_cast<std::size_t>(item)] : nullptr;
}

void RetroPixelcadeReviewModel::SetCellWidth(int width)
{
    if (width == m_cellWidth)
        return;
    m_cellWidth = width;
    Reset.Emit();
}

std::string RetroPixelcadeReviewModel::ScoreText(double score)
{
    return std::format("{}%", static_cast<int>(std::lround(score * 100.0)));
}

RetroMediaCellLook RetroPixelcadeReviewModel::Look(int item) const
{
    RetroMediaCellLook look;
    const Item* found = ItemAt(item);
    if (found == nullptr)
        return look;
    look.file = found->entry.file.generic_string();
    look.line1 = found->entry.gameName;
    look.line2 = found->romName.empty() ? std::string("(no ROM file)") : found->romName;
    look.line3 = found->entry.fileName + " (" + ScoreText(found->entry.score) + ")";
    return look;
}

std::string RetroPixelcadeReviewModel::ToolTipOfItem(int item) const
{
    const Item* found = ItemAt(item);
    if (found == nullptr)
        return {};
    return std::format("{} ({}): {}\nROM: {}\nCandidate marquee: {}\nMatch score: {}\nSlot: {}", found->entry.gameName, found->entry.systemId, "questionable match",
                       found->romName, found->entry.file.generic_string(), ScoreText(found->entry.score), found->entry.slotName);
}

std::string RetroPixelcadeReviewModel::ItemText(int item) const
{
    const Item* found = ItemAt(item);
    return found != nullptr ? found->entry.gameName : std::string();
}

GDESize RetroPixelcadeReviewModel::CellSize() const
{
    return RetroMediaCellPainter::CellSize(static_cast<float>(m_cellWidth));
}

void RetroPixelcadeReviewModel::PaintItem(GDEPaintContext& context, int item, const GDERect& rect, GDEWidgetState state) const
{
    RetroMediaCellPainter::Paint(context, rect, state, m_thumbnails, Look(item));
}

void RetroPixelcadeReviewModel::OnThumbnailChanged(const std::string& key)
{
    (void)key;
    if (!m_items.empty())
        ItemsChanged.Emit(0, ItemCount());
}

} // namespace RetroManager
