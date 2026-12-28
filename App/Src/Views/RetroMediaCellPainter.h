#pragma once

#include "Foundation/GDEGeometry.h"
#include "Views/RetroMediaCellLook.h"
#include "Widgets/GDEWidget.h"

namespace GenericData
{
class GDEPaintContext;
class GDEThumbnailCache;
} // namespace GenericData

namespace RetroManager
{

// Draws one cell of a media grid: the picture (a thumbnail that a GDEThumbnailCache decodes off the main thread, requested while painting), the
// "No Image" placeholder, the marks (lock, alternatives, current, preferred) and the three text lines. No instances.
class RetroMediaCellPainter
{
public:
    RetroMediaCellPainter() = delete;

    // The size of a cell whose picture area is `width` wide (and as high).
    [[nodiscard]] static GenericData::GDESize CellSize(float width);
    // `rect` is the cell in the view's local coordinates; the view has drawn the cell's background.
    static void Paint(GenericData::GDEPaintContext& context, const GenericData::GDERect& rect, GenericData::GDEWidgetState state,
                      GenericData::GDEThumbnailCache& thumbnails, const RetroMediaCellLook& look);
};

} // namespace RetroManager
