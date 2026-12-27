#pragma once

#include <string_view>

namespace RetroManager
{

// What a downloaded body must look like before it is kept as an image (ported from the old ScraperWorker). Deliberately conservative: a
// false "no" costs a good image, a false "yes" only a file that does not open. No instances.
class ScrapeImageCheck
{
public:
    ScrapeImageCheck() = delete;

    // The start of a real image file: PNG, JPEG, GIF, BMP or WebP signature and at least 16 bytes.
    [[nodiscard]] static bool LooksLikeValidImage(std::string_view data);
    // SVG is text: an <svg element within the first 512 bytes, and at least 32 bytes.
    [[nodiscard]] static bool LooksLikeValidSvg(std::string_view data);
    // ScreenScraper's "NOMEDIA" body (trimmed, case ignored): the catalogue claimed a file the server does not have; retrying the same
    // URL can never help.
    [[nodiscard]] static bool IsNoMediaSentinel(std::string_view data);
};

} // namespace RetroManager
