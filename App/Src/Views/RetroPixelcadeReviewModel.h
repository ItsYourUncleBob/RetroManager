#pragma once

#include <string>
#include <vector>

#include "Models/GDEGridModel.h"
#include "Scraper/Pixelcade/PixelcadeReviewEntry.h"
#include "Views/RetroMediaCellLook.h"
#include "Views/RetroMediaToolTipSource.h"

namespace GenericData
{
class GDEThumbnailCache;
}

namespace RetroManager
{

// One page of the Review Pixelcade Matches dialog: a cell for each questionable match, drawn like the Media panel's cells: the candidate marquee as the
// picture, the game's name, its ROM file name and the candidate's file name with the score. Thumbnails come from the dialog's GDEThumbnailCache (decoded on
// the workers) when a cell is painted.
class RetroPixelcadeReviewModel : public GenericData::GDEGridModel, public RetroMediaToolTipSource
{
public:
    struct Item
    {
        PixelcadeReviewEntry entry;
        // The file name of the game's ROM ("Mystic Quest.sfc"); empty when it has none.
        std::string romName;
    };

    // `thumbnails` must outlive the model.
    explicit RetroPixelcadeReviewModel(GenericData::GDEThumbnailCache& thumbnails);
    ~RetroPixelcadeReviewModel() override;

    void SetItems(std::vector<Item> items);
    [[nodiscard]] const Item* ItemAt(int item) const;
    void SetCellWidth(int width);
    [[nodiscard]] int CellWidth() const { return m_cellWidth; }

    // "87%".
    [[nodiscard]] static std::string ScoreText(double score);
    [[nodiscard]] RetroMediaCellLook Look(int item) const;

    std::string ToolTipOfItem(int item) const override;
    int ItemCount() const override { return static_cast<int>(m_items.size()); }
    std::string ItemText(int item) const override;
    GenericData::GDESize CellSize() const override;
    void PaintItem(GenericData::GDEPaintContext& context, int item, const GenericData::GDERect& rect, GenericData::GDEWidgetState state) const override;

private:
    void OnThumbnailChanged(const std::string& key);

    GenericData::GDEThumbnailCache& m_thumbnails;
    std::vector<Item> m_items;
    int m_cellWidth = 200;
};

} // namespace RetroManager
