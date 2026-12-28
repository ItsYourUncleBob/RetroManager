#pragma once

#include <expected>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "Error.h"
#include "GDImage.h"
#include "Imaging/MixOperation.h"

namespace RetroManager
{

// The image operations of a mix layer on a GDImage (the old GDEImageClip, GDEImageResize and GDEImageTransform). Pure and thread-safe: they
// touch only their arguments. A warning is returned as text (never logged from a worker): the caller shows it.
class MixImageOps
{
public:
    MixImageOps() = delete;

    // Applies one operation. An operation that does nothing (inert, or in conflict: a target and a scale on one axis) returns the input
    // itself; `warning`, when not null, then gets the reason if there is one worth showing (an inert operation has none).
    // The Error is for an image that is not valid or a result over GDImage::DefaultMaxPixels.
    [[nodiscard]] static std::expected<std::shared_ptr<const GenericData::GDImage>, GenericData::Error>
    Apply(std::shared_ptr<const GenericData::GDImage> input, const MixOperation& operation, std::string* warning = nullptr);

    // Applies the operations in order; the warnings are appended to `warnings` (when not null), each starting with the operation's name.
    [[nodiscard]] static std::expected<std::shared_ptr<const GenericData::GDImage>, GenericData::Error>
    ApplyAll(std::shared_ptr<const GenericData::GDImage> input, std::span<const MixOperation> operations, std::vector<std::string>* warnings = nullptr);
};

} // namespace RetroManager
