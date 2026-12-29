#pragma once

#include <cstdint>
#include <filesystem>
#include <string_view>

#include "Scraper/Media/MediaKinds.h"

namespace RetroManager
{

// What a downloaded video or manual must look like before it is kept (a picture is checked by decoding: ScrapeImageCheck). Only the size and
// the leading bytes are looked at; the file is never read whole and never decoded. Deliberately conservative like the picture check: a false
// "no" costs a good file, a false "yes" only a file that does not open. No instances.
class ScrapeFileCheck
{
public:
    ScrapeFileCheck() = delete;

    // How many leading bytes the checks look at.
    static constexpr std::size_t LeadingBytes = 1024;

    // Video: an ISO base media file (MP4, M4V, MOV: "ftyp" at byte 4), a Matroska or WebM file (EBML header) or an AVI file (RIFF ... "AVI ").
    // Document: "%PDF-" within the first 1024 bytes (the PDF specification allows some bytes in front of it). At least 12 bytes either way.
    // A Picture is not judged here: false.
    [[nodiscard]] static bool LooksValid(MediaKind kind, std::string_view leading);

    // The file is not empty and its leading bytes look right. `size` is the file's size (0 when it cannot be read). False when the file does
    // not exist or cannot be read.
    [[nodiscard]] static bool FileLooksValid(MediaKind kind, const std::filesystem::path& file, std::uint64_t& size);

    // The file holds ScreenScraper's "NOMEDIA" answer (a few bytes): the server has no such file.
    [[nodiscard]] static bool IsNoMedia(const std::filesystem::path& file);
};

} // namespace RetroManager
