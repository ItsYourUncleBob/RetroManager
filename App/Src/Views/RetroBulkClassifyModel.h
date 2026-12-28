#pragma once

#include <string>
#include <vector>

#include "GDDocument.h"
#include "Models/GDEGridModel.h"
#include "Scraper/Media/MediaAvailability.h"
#include "Scraper/Media/MediaCell.h"
#include "Scraper/Media/ResolvedSlot.h"
#include "UniqueId.h"
#include "Views/RetroMediaCellLook.h"
#include "Views/RetroMediaToolTipSource.h"

namespace GenericData
{
class GDEThumbnailCache;
}

namespace RetroManager
{

// One page of the Bulk Classify dialog: one cell per game, the same slot in each. The cell is the Media panel's (MediaCell, drawn by
// RetroMediaCellPainter) with the game's name as its label. What costs something is asked for painted cells only and remembered until the next
// SetItems: the pixel size and the alternatives mark. Thumbnails come from the dialog's GDEThumbnailCache (decoded on the workers), requested while
// painting, so only the visible cells of the page load.
class RetroBulkClassifyModel : public GenericData::GDEGridModel, public RetroMediaToolTipSource
{
public:
    struct Item
    {
        GenericData::UniqueId gameId;
        // A full resolution of the game (pointers into the project: valid until the project changes; the dialog rebuilds the page then).
        ResolvedSlots resolved;
        MediaCell cell;
    };

    // Both must outlive the model.
    RetroBulkClassifyModel(GenericData::GDEThumbnailCache& thumbnails, MediaAvailability& availability);
    ~RetroBulkClassifyModel() override;

    // The page's items; `document` finds the games again.
    void SetItems(std::vector<Item> items, const GenericData::GDDocument* document);
    [[nodiscard]] const Item* ItemAt(int item) const;
    [[nodiscard]] int ItemOfGame(const GenericData::UniqueId& gameId) const;
    void SetCellWidth(int width);

    // What the cell shows now (asks for the size and the alternatives mark, once).
    [[nodiscard]] RetroMediaCellLook Look(int item) const;
    [[nodiscard]] int AlternativesAsked() const { return m_asked; }

    int ItemCount() const override { return static_cast<int>(m_items.size()); }
    std::string ToolTipOfItem(int item) const override;
    std::string ItemText(int item) const override;
    GenericData::GDESize CellSize() const override;
    void PaintItem(GenericData::GDEPaintContext& context, int item, const GenericData::GDERect& rect, GenericData::GDEWidgetState state) const override;

private:
    void OnThumbnailChanged(const std::string& key);

    GenericData::GDEThumbnailCache& m_thumbnails;
    MediaAvailability& m_availability;
    const GenericData::GDDocument* m_document = nullptr;
    std::vector<Item> m_items;
    int m_cellWidth = 150;
    mutable std::vector<signed char> m_alternatives;
    mutable std::vector<std::string> m_sizes;
    mutable std::vector<bool> m_sizeKnown;
    mutable int m_asked = 0;
};

} // namespace RetroManager
