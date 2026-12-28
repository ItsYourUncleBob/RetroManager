#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>

#include "Export/ExportCopyOutcome.h"
#include "Imaging/MixPlan.h"

namespace RetroManager
{

// The pictures of mixes that the export composes itself (origin kind Composed).
//
// Size: the real size is known only when the picture has been composed, but the plan, the totals and the free-space check need a number first.
// The estimate is 2 bytes per pixel of the canvas (width x height x 2): about half of the 4 bytes of the uncompressed picture, which is what a PNG
// of artwork (a logo over fan art) comes to; it errs on the high side so that the free-space check is careful, and the plan marks the number as
// an estimate ("about"). The manifest records the real size of the file after it is written.
class ExportComposedMedia
{
public:
    ExportComposedMedia() = delete;

    static constexpr std::uint64_t BytesPerPixel = 2;

    // The estimate for the active level of the plan (0 when it has none).
    [[nodiscard]] static std::uint64_t EstimateBytes(const MixPlan& plan);

    // Composes the picture of the plan, encodes it as a PNG and writes it to `target` the way ExportFileCopier writes a copy: to a part file
    // beside the target (never read back or compared: there is nothing to compare it with, so the export's verify option does not apply),
    // renamed to the target at the end. An Add (`replace` false) never replaces a file that appeared meanwhile (Conflict). A picture that
    // cannot be composed or encoded (a source file that cannot be decoded) or written is Failed; a cancel leaves no part file. Any thread.
    [[nodiscard]] static ExportCopyOutcome Write(const MixPlan& plan, const std::filesystem::path& target, bool replace, const std::atomic<bool>* cancel);
};

} // namespace RetroManager
