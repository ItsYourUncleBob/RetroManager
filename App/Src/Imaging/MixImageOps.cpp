#include "Imaging/MixImageOps.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "GDAffine2D.h"
#include "GDImageOps.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::GDAffine2D;
using GenericData::GDImage;
using GenericData::GDImageFilter;
using GenericData::GDImageOps;
using GenericData::GDPoint2D;
using GenericData::GDRectI;

namespace
{

using ImagePtr = std::shared_ptr<const GDImage>;

// Qt's QSize::scaled(w, h, KeepAspectRatio) on whole numbers (the old code used it): integer division, truncating.
void FitKeepingAspect(int sourceWidth, int sourceHeight, int boxWidth, int boxHeight, int& width, int& height)
{
    const std::int64_t byHeight = static_cast<std::int64_t>(boxHeight) * sourceWidth / sourceHeight;
    if (byHeight <= boxWidth)
    {
        width = static_cast<int>(byHeight);
        height = boxHeight;
    }
    else
    {
        width = boxWidth;
        height = static_cast<int>(static_cast<std::int64_t>(boxWidth) * sourceHeight / sourceWidth);
    }
}

// The rounding of qRound: half away from zero.
int Round(double value)
{
    return static_cast<int>(std::lround(value));
}

std::expected<ImagePtr, Error> Clip(const ImagePtr& input, const MixOperation& op)
{
    const int sourceWidth = input->width;
    const int sourceHeight = input->height;
    const int wantedWidth = Round(op.clipWidth);
    const int wantedHeight = Round(op.clipHeight);
    const int cropWidth = wantedWidth > 0 ? std::min(wantedWidth, sourceWidth) : sourceWidth;
    const int cropHeight = wantedHeight > 0 ? std::min(wantedHeight, sourceHeight) : sourceHeight;
    int x = 0;
    int y = 0;
    switch (op.clipAnchor)
    {
    case ClipAnchor::TopLeft:
    case ClipAnchor::CenterLeft:
    case ClipAnchor::BottomLeft:
        x = 0;
        break;
    case ClipAnchor::TopCenter:
    case ClipAnchor::Center:
    case ClipAnchor::BottomCenter:
        x = (sourceWidth - cropWidth) / 2;
        break;
    case ClipAnchor::TopRight:
    case ClipAnchor::CenterRight:
    case ClipAnchor::BottomRight:
        x = sourceWidth - cropWidth;
        break;
    }
    switch (op.clipAnchor)
    {
    case ClipAnchor::TopLeft:
    case ClipAnchor::TopCenter:
    case ClipAnchor::TopRight:
        y = 0;
        break;
    case ClipAnchor::CenterLeft:
    case ClipAnchor::Center:
    case ClipAnchor::CenterRight:
        y = (sourceHeight - cropHeight) / 2;
        break;
    case ClipAnchor::BottomLeft:
    case ClipAnchor::BottomCenter:
    case ClipAnchor::BottomRight:
        y = sourceHeight - cropHeight;
        break;
    }
    if (x == 0 && y == 0 && cropWidth == sourceWidth && cropHeight == sourceHeight)
        return input;
    std::shared_ptr<GDImage> cropped = GDImageOps::Crop(*input, GDRectI{x, y, cropWidth, cropHeight});
    if (!cropped)
        return std::unexpected(Error("Clip: nothing is left of the image"));
    return ImagePtr(std::move(cropped));
}

std::expected<ImagePtr, Error> Resize(const ImagePtr& input, const MixOperation& op, std::string* warning)
{
    const bool widthConflict = op.targetWidth > 0 && op.scaleWidth != 0.0;
    const bool heightConflict = op.targetHeight > 0 && op.scaleHeight != 0.0;
    if (widthConflict || heightConflict)
    {
        if (warning != nullptr)
            *warning = "a target size and a scale on the same axis conflict: the operation does nothing";
        return input;
    }
    const double w = input->width;
    const double h = input->height;
    int outWidth = 0;
    int outHeight = 0;
    switch (op.method)
    {
    case ResizeMethod::Uniform:
        if (op.targetWidth > 0 && op.targetHeight > 0)
            FitKeepingAspect(input->width, input->height, op.targetWidth, op.targetHeight, outWidth, outHeight);
        else if (op.targetWidth > 0)
        {
            outWidth = op.targetWidth;
            outHeight = Round(h * (static_cast<double>(op.targetWidth) / w));
        }
        else if (op.targetHeight > 0)
        {
            outWidth = Round(w * (static_cast<double>(op.targetHeight) / h));
            outHeight = op.targetHeight;
        }
        else if (op.scaleWidth != 0.0 || op.scaleHeight != 0.0)
        {
            double factor = 0.0;
            if (op.scaleWidth != 0.0 && op.scaleHeight != 0.0)
            {
                if (std::fabs(op.scaleWidth - op.scaleHeight) > 1e-6 * std::max(std::fabs(op.scaleWidth), std::fabs(op.scaleHeight)))
                    if (warning != nullptr)
                        *warning = "Uniform with a different ScaleWidth and ScaleHeight: ScaleWidth is used";
                factor = op.scaleWidth;
            }
            else
                factor = op.scaleWidth != 0.0 ? op.scaleWidth : op.scaleHeight;
            outWidth = Round(w * factor);
            outHeight = Round(h * factor);
        }
        else
            return input; // an inert operation: no warning
        break;
    case ResizeMethod::Horizontal:
        if (op.targetWidth > 0)
        {
            outWidth = op.targetWidth;
            outHeight = input->height;
        }
        else if (op.scaleWidth != 0.0)
        {
            outWidth = Round(w * op.scaleWidth);
            outHeight = input->height;
        }
        else
        {
            if ((op.targetHeight > 0 || op.scaleHeight != 0.0) && warning != nullptr)
                *warning = "Horizontal ignores a height: no width is set, so the operation does nothing";
            return input;
        }
        break;
    case ResizeMethod::Vertical:
        if (op.targetHeight > 0)
        {
            outWidth = input->width;
            outHeight = op.targetHeight;
        }
        else if (op.scaleHeight != 0.0)
        {
            outWidth = input->width;
            outHeight = Round(h * op.scaleHeight);
        }
        else
        {
            if ((op.targetWidth > 0 || op.scaleWidth != 0.0) && warning != nullptr)
                *warning = "Vertical ignores a width: no height is set, so the operation does nothing";
            return input;
        }
        break;
    }
    if (outWidth <= 0 || outHeight <= 0)
    {
        if (warning != nullptr)
            *warning = "the computed size is not valid: the operation does nothing";
        return input;
    }
    std::shared_ptr<GDImage> resized = GDImageOps::Resize(*input, outWidth, outHeight, GDImageFilter::Smooth);
    if (!resized)
        return std::unexpected(Error("Resize: the image of " + std::to_string(outWidth) + " x " + std::to_string(outHeight) + " pixels is too large"));
    return ImagePtr(std::move(resized));
}

// The ceiling of a size, forgiving the rounding noise of a rotation by a right angle.
int CeilSize(double value)
{
    return std::max(1, static_cast<int>(std::ceil(value - 1e-9)));
}

// qCeil(qAbs(value)), forgiving noise.
int CeilAbs(double value)
{
    return static_cast<int>(std::ceil(std::fabs(value) - 1e-9));
}

std::expected<ImagePtr, Error> Transform(const ImagePtr& input, const MixOperation& op)
{
    if (op.rotation == 0.0 && op.translateX == 0.0 && op.translateY == 0.0)
        return input;
    ImagePtr rotated = input;
    if (op.rotation != 0.0)
    {
        // The bounds of the image rotated about its top-left corner; the result is shifted so that they start at (0, 0): the image is turned
        // about its own centre and the canvas grows to hold it.
        const GDAffine2D turn = GDAffine2D::RotationDegrees(op.rotation);
        const GDPoint2D corners[4] = {turn.Apply(0.0, 0.0), turn.Apply(input->width, 0.0), turn.Apply(0.0, input->height),
                                      turn.Apply(input->width, input->height)};
        double minX = corners[0].x;
        double maxX = corners[0].x;
        double minY = corners[0].y;
        double maxY = corners[0].y;
        for (const GDPoint2D& corner : corners)
        {
            minX = std::min(minX, corner.x);
            maxX = std::max(maxX, corner.x);
            minY = std::min(minY, corner.y);
            maxY = std::max(maxY, corner.y);
        }
        std::shared_ptr<GDImage> target = GDImageOps::Create(CeilSize(maxX - minX), CeilSize(maxY - minY));
        if (!target)
            return std::unexpected(Error("Transform: the rotated image is too large"));
        const GDAffine2D place = GDAffine2D::Multiply(GDAffine2D::Translation(-minX, -minY), turn);
        if (auto drawn = GDImageOps::Draw(*target, *input, place, 1.0, GDImageFilter::Smooth); !drawn)
            return std::unexpected(drawn.error());
        rotated = target;
    }
    if (op.translateX == 0.0 && op.translateY == 0.0)
        return rotated;
    std::shared_ptr<GDImage> output = GDImageOps::Create(rotated->width + CeilAbs(op.translateX), rotated->height + CeilAbs(op.translateY));
    if (!output)
        return std::unexpected(Error("Transform: the translated image is too large"));
    if (auto drawn = GDImageOps::Draw(*output, *rotated, GDAffine2D::Translation(std::max(0.0, op.translateX), std::max(0.0, op.translateY)), 1.0,
                                      GDImageFilter::Smooth);
        !drawn)
        return std::unexpected(drawn.error());
    return ImagePtr(std::move(output));
}

} // namespace

std::expected<std::shared_ptr<const GDImage>, Error> MixImageOps::Apply(std::shared_ptr<const GDImage> input, const MixOperation& operation,
                                                                         std::string* warning)
{
    if (!input || !input->IsValid())
        return std::unexpected(Error("An image operation was given an image that is not valid"));
    switch (operation.kind)
    {
    case MixOperation::Kind::Clip:
        return Clip(input, operation);
    case MixOperation::Kind::Resize:
        return Resize(input, operation, warning);
    case MixOperation::Kind::Transform:
        return Transform(input, operation);
    }
    return input;
}

std::expected<std::shared_ptr<const GDImage>, Error> MixImageOps::ApplyAll(std::shared_ptr<const GDImage> input, std::span<const MixOperation> operations,
                                                                            std::vector<std::string>* warnings)
{
    for (const MixOperation& operation : operations)
    {
        std::string warning;
        auto next = Apply(std::move(input), operation, &warning);
        if (!next)
            return std::unexpected(Error(operation.name + ": " + std::string(next.error().Message())));
        input = std::move(*next);
        if (!warning.empty() && warnings != nullptr)
            warnings->push_back(operation.name + ": " + warning);
    }
    return input;
}

} // namespace RetroManager
