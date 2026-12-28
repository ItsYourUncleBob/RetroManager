#pragma once

#include <string>
#include <vector>

#include "Models/GDEGridModel.h"
#include "Scraper/Media/AlternativesCollector.h"
#include "Views/RetroMediaCellLook.h"

namespace GenericData
{
class GDEThumbnailCache;
}

namespace RetroManager
{

// The pictures of the Alternatives dialog, one cell each: the thumbnail, the source and region, the type when the slot's chain has several, the
// pixel size, and the marks for the picture the slot shows now and for the one pinned as preferred. The entries start as what AlternativesCollector
// found; the ones a fetch brings are appended as they arrive.
class RetroAlternativesModel : public GenericData::GDEGridModel
{
public:
    explicit RetroAlternativesModel(GenericData::GDEThumbnailCache& thumbnails);
    ~RetroAlternativesModel() override;

    // The type words are shown on the cells (the slot's chain has several types).
    void SetShowType(bool show) { m_showType = show; }
    void SetEntries(std::vector<AlternativeEntry> entries);
    // Adds an entry unless the same picture is listed already (AlternativesCollector::SamePicture); false then.
    bool Append(AlternativeEntry entry);
    [[nodiscard]] const AlternativeEntry* EntryAt(int item) const;
    [[nodiscard]] const std::vector<AlternativeEntry>& Entries() const { return m_entries; }
    // The item of the entry marked current, or -1.
    [[nodiscard]] int CurrentItem() const;

    [[nodiscard]] RetroMediaCellLook Look(int item) const;
    void SetCellWidth(int width);
    [[nodiscard]] int CellWidth() const { return m_cellWidth; }

    int ItemCount() const override { return static_cast<int>(m_entries.size()); }
    std::string ItemText(int item) const override;
    GenericData::GDESize CellSize() const override;
    void PaintItem(GenericData::GDEPaintContext& context, int item, const GenericData::GDERect& rect, GenericData::GDEWidgetState state) const override;

private:
    void OnThumbnailChanged(const std::string& key);

    GenericData::GDEThumbnailCache& m_thumbnails;
    std::vector<AlternativeEntry> m_entries;
    bool m_showType = false;
    int m_cellWidth = 160;
};

} // namespace RetroManager
