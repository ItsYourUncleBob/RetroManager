#pragma once

#include <memory>
#include <string>

namespace GenericData
{
class GDEThumbnailLoader;
}

namespace RetroManager
{

// What one cell of a media grid shows, in words and flags: the Media panel and the Alternatives dialog fill it in and RetroMediaCellPainter
// draws it. Plain data, so a test can say exactly what a cell shows without reading a draw list.
struct RetroMediaCellLook
{
    // The image file (UTF-8, absolute); empty when there is none.
    std::string file;
    // Supplies the bytes of the picture when `file` is a key and not a file (a mix cell: the composite of a plan); null for a plain file.
    std::shared_ptr<GenericData::GDEThumbnailLoader> loader;
    // Drawn in the picture's place when there is no image ("No Image").
    std::string placeholder = "No Image";
    // A video or manual (MediaKinds) shows no thumbnail (`file` stays empty): this icon, and the extension under it ("MP4", "PDF"), take the place of the picture.
    std::string kindIcon;
    std::string kindText;
    // The three text lines under the picture.
    std::string line1;
    std::string line2;
    std::string line3;
    // Line 2 is drawn in the warning colour ("Missing").
    bool line2Warning = false;
    // The lock mark: the node is locked (the person chose it).
    bool locked = false;
    // The alternatives mark: the slot has other pictures.
    bool alternatives = false;
    // The warning mark: the image no longer fits the slot's configuration (the tooltip says why; a scrape replaces it).
    bool configMismatch = false;
    // The Alternatives dialog's marks: the image the slot shows now, and the one pinned as preferred.
    bool current = false;
    bool preferred = false;
};

} // namespace RetroManager
