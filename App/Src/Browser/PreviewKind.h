#pragma once

namespace RetroManager
{

// What the image browser's preview does with a file.
enum class PreviewKind
{
    // Decoded and shown as a picture (PNG, JPEG, BMP, GIF, TGA).
    Image,
    // The first few kilobytes are shown as text.
    Text,
    // Only the name, size, date and link information are shown.
    Other
};

} // namespace RetroManager
