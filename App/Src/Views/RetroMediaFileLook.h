#pragma once

#include <filesystem>
#include <string>

#include "Scraper/Media/MediaKinds.h"
#include "Views/RetroMediaCellLook.h"

namespace RetroManager
{

// How a cell shows a video or a manual (MediaKinds): the kind's icon and the extension where the thumbnail would be, and "MP4, 12.3 MB" as its detail line.
// The media cells of the Media panel and the Alternatives dialog use it, so that no cell asks the thumbnail loader to decode such a file. No instances.
class RetroMediaFileLook
{
public:
    RetroMediaFileLook() = delete;

    // "MP4, 12.3 MB"; the extension alone when the size cannot be read; empty when `file` is empty.
    [[nodiscard]] static std::string Detail(const std::filesystem::path& file);
    // Puts the icon and the extension of `kind` in `look` (and the placeholder "No Video" / "No Manual" for a file that is not there). `look.file` is cleared.
    static void Apply(RetroMediaCellLook& look, MediaKind kind, const std::filesystem::path& file);
};

} // namespace RetroManager