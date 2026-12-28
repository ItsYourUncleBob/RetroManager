#pragma once

#include <string>
#include <vector>

#include <memory>

#include "Imaging/MixCell.h"
#include "Models/GDEGridModel.h"
#include "Scraper/Media/MediaAvailability.h"
#include "Scraper/Media/MediaCell.h"
#include "Scraper/Media/ResolvedSlot.h"
#include "Views/RetroMediaCellLook.h"
#include "Views/RetroMediaToolTipSource.h"

namespace GenericData
{
class GDEThumbnailCache;
}

namespace RetroManager
{

class RetroGame;

// The cells of the Media panel: what a game (or a system) shows, one cell per slot and per orphaned node (MediaCellBuilder), drawn by
// RetroMediaCellPainter. The things that cost something are asked for the cells that are painted only, and remembered until the next SetGame /
// SetSystem: the pixel size (the header of the file) and whether the slot has alternatives (MediaAvailability: the cache counts, no network).
// Thumbnails come from the GDEThumbnailCache, which decodes on the workers; the model repaints when one is ready.
//
// The model keeps the resolution (pointers into the project) until the next SetGame / SetSystem / Clear: the panel refreshes it on every change of
// the project, and an action looks the slot up again by its id.
class RetroMediaCellModel : public GenericData::GDEGridModel, public RetroMediaToolTipSource
{
public:
    // Both must outlive the model.
    RetroMediaCellModel(GenericData::GDEThumbnailCache& thumbnails, MediaAvailability& availability);
    ~RetroMediaCellModel() override;

    // The cells of a game; `game` must stay in the project until the next call.
    // `mixCells` are shown after the slots and the orphans (MixCellBuilder).
    void SetGame(const RetroGame& game, ResolvedSlots resolved, std::vector<MixCell> mixCells = {});
    // The cells of a system's own media.
    void SetSystem(ResolvedSlots resolved);
    void Clear();

    [[nodiscard]] const ResolvedSlots& Resolved() const { return m_resolved; }
    [[nodiscard]] const std::vector<MediaCell>& Cells() const { return m_cells; }
    [[nodiscard]] const MediaCell* CellAt(int item) const;
    // The slot or orphan of a cell in the resolution.
    [[nodiscard]] const ResolvedSlot* SlotOf(const MediaCell& cell) const;
    [[nodiscard]] const ResolvedOrphan* OrphanOf(const MediaCell& cell) const;
    // The mix cell of a cell of kind Mix; null for the others.
    [[nodiscard]] const MixCell* MixOf(const MediaCell& cell) const;
    [[nodiscard]] const std::vector<MixCell>& MixCells() const { return m_mixCells; }
    // The item of the cell for a slot id or a node id; -1 when none.
    [[nodiscard]] int ItemOfSlot(const GenericData::UniqueId& slotId) const;
    [[nodiscard]] int ItemOfNode(const GenericData::UniqueId& nodeId) const;

    // The width of the picture area of a cell, in logical units.
    void SetCellWidth(int width);
    [[nodiscard]] int CellWidth() const { return m_cellWidth; }

    // What the cell shows now (asks for the size and the alternatives mark, once).
    [[nodiscard]] RetroMediaCellLook Look(int item) const;
    // "320 x 240", or empty when the file has no readable size.
    [[nodiscard]] std::string SizeText(int item) const;
    [[nodiscard]] bool HasAlternatives(int item) const;
    // How often the alternatives were asked since the last SetGame / SetSystem (the mark of a cell is asked once, and only when it is painted).
    [[nodiscard]] int AlternativesAsked() const { return m_asked; }

    std::string ToolTipOfItem(int item) const override;

    int ItemCount() const override { return static_cast<int>(m_cells.size()); }
    std::string ItemText(int item) const override;
    GenericData::GDESize CellSize() const override;
    void PaintItem(GenericData::GDEPaintContext& context, int item, const GenericData::GDERect& rect, GenericData::GDEWidgetState state) const override;

private:
    void Take(ResolvedSlots resolved, std::vector<MixCell> mixCells);
    void OnThumbnailChanged(const std::string& key);

    GenericData::GDEThumbnailCache& m_thumbnails;
    MediaAvailability& m_availability;
    const RetroGame* m_game = nullptr;
    ResolvedSlots m_resolved;
    std::vector<MediaCell> m_cells;
    std::vector<MixCell> m_mixCells;
    // The loader of each mix cell (null when it has no picture).
    std::vector<std::shared_ptr<GenericData::GDEThumbnailLoader>> m_mixLoaders;
    int m_cellWidth = 160;
    mutable std::vector<signed char> m_alternatives; // -1 not asked, 0 no, 1 yes
    mutable std::vector<std::string> m_sizes;
    mutable std::vector<bool> m_sizeKnown;
    mutable int m_asked = 0;
};

} // namespace RetroManager
