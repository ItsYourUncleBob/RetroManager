#pragma once

#include <cstdint>
#include <expected>

#include "Error.h"
#include "GDImage.h"
#include "Imaging/MixComposeResult.h"
#include "Imaging/MixPlan.h"

namespace RetroManager
{

struct MixComposeOptions
{
    // A source file with more pixels than this is an Error.
    std::uint64_t maxSourcePixels = GenericData::GDImage::DefaultMaxPixels;
    // The canvas, and the flattened picture of a layer with nested layers, must not have more pixels than this.
    std::uint64_t maxCanvasPixels = 64ull * 1024 * 1024;
    std::uint64_t maxGroupPixels = 16ull * 1024 * 1024;
    // An editor's preview: a layer whose file is missing is left out (its outline is still reported) instead of being an Error.
    bool skipMissing = false;
};

// Draws a level of a MixPlan on a transparent canvas. Pure and thread-safe: it reads the plan and the source files and touches nothing else, so
// a worker may call it on a copy of a plan made on the main thread.
//
// Rules:
//   - Layers are drawn back to front by ZIndex, stable (equal values keep the tree order); the same among the nested layers of a layer.
//   - A layer's own content (the decoded file after its image operations) fills its box (GDImageOps::DrawScaled, Smooth for TextureFilter
//     Bilinear, Nearest for Nearest); a solid-colour layer fills its box with FillColor (rotation and opacity respected).
//   - Nested layers are drawn over the layer's content, placed against the layer's box (their Anchor is a fraction of it), and are never
//     clipped to the layer's box, only to the canvas.
//   - A layer with nested layers is flattened (its own content and its nested layers, at the size of its box, on a transparent picture
//     that is as large as their union), and the flattened picture is then rotated about the layer's pivot and faded by its opacity as a
//     whole, as the old tool did: the opacities of the nested layers multiply with those of their ancestors, and a parent's rotation
//     turns its children with it. A layer without nested layers is drawn directly.
//   - A file that cannot be decoded, a result over the pixel limits or an incomplete level is an Error that names the layer.
class MixCompositor
{
public:
    MixCompositor() = delete;

    // The active level of the plan; an Error that says what is missing when there is none.
    [[nodiscard]] static std::expected<MixComposeResult, GenericData::Error> Compose(const MixPlan& plan, const MixComposeOptions& options = {});
    // A given level of the plan, complete or not (with `skipMissing` an incomplete level draws what it has).
    [[nodiscard]] static std::expected<MixComposeResult, GenericData::Error> ComposeLevel(const MixPlan& plan, int levelIndex,
                                                                                         const MixComposeOptions& options = {});
};

} // namespace RetroManager
