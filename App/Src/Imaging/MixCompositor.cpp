#include "Imaging/MixCompositor.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <string>

#include "GDAffine2D.h"
#include "GDImageOps.h"
#include "Imaging/MixImageOps.h"
#include "Imaging/MixLayout.h"
#include "Path.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::GDAffine2D;
using GenericData::GDImage;
using GenericData::GDImageFilter;
using GenericData::GDImageOps;
using GenericData::GDPoint2D;
using GenericData::GDRectF;

namespace
{

using ImagePtr = std::shared_ptr<const GDImage>;

struct Context
{
    const MixComposeOptions& options;
    std::map<std::string, ImagePtr> decoded;
    std::vector<std::string> warnings;
};

// A layer made ready to draw: its content decoded and placed, its nested layers prepared and, when it has any that draw, the flattened picture
// of the layer with them.
struct Prepared
{
    const MixLayerPlan* plan = nullptr;
    MixPlacement place;
    ImagePtr content;
    std::shared_ptr<GDImage> solid;
    std::vector<Prepared> children;
    std::shared_ptr<GDImage> group;
    double groupX = 0.0;
    double groupY = 0.0;
    bool drawn = false;
    // The bounding box of what the layer draws, in the coordinates of its parent box.
    double minX = 0.0;
    double minY = 0.0;
    double maxX = 0.0;
    double maxY = 0.0;
};

GDImageFilter FilterOf(const MixLayerPlan& layer)
{
    return layer.filter == TextureFilterMode::Bilinear ? GDImageFilter::Smooth : GDImageFilter::Nearest;
}

GDAffine2D LocalToParent(const MixPlacement& place)
{
    return GDAffine2D::Multiply(GDAffine2D::Translation(place.left, place.top), GDAffine2D::RotationDegrees(place.rotation, place.pivotX, place.pivotY));
}

std::expected<ImagePtr, Error> LoadContent(const MixLayerPlan& layer, Context& context)
{
    if (layer.kind == MixLayerKind::SolidColor || layer.source.kind == MixSourcePlan::Kind::None)
        return ImagePtr();
    if (!layer.source.exists || layer.source.file.empty())
    {
        if (context.options.skipMissing)
            return ImagePtr();
        return std::unexpected(Error("Layer " + layer.name + ": " + layer.source.label + " has no image (" + layer.source.reason + ")"));
    }
    const std::string key = GenericData::Path::ToUtf8(layer.source.file);
    ImagePtr image;
    if (const auto found = context.decoded.find(key); found != context.decoded.end())
        image = found->second;
    else
    {
        auto decoded = GDImage::DecodeFile(layer.source.file, context.options.maxSourcePixels);
        if (!decoded)
            return std::unexpected(Error("Layer " + layer.name + ": " + std::string(decoded.error().Message())));
        image = *decoded;
        context.decoded.emplace(key, image);
    }
    if (layer.operations.empty())
        return image;
    auto processed = MixImageOps::ApplyAll(image, layer.operations, &context.warnings);
    if (!processed)
        return std::unexpected(Error("Layer " + layer.name + ": " + std::string(processed.error().Message())));
    return *processed;
}

std::expected<void, Error> DrawImage(GDImage& target, const GDImage& image, const GDRectF& rect, double rotation, const GDPoint2D& pivot, double opacity,
                                     const MixLayerPlan& layer)
{
    auto result = GDImageOps::DrawScaled(target, image, rect, rotation, pivot, opacity, FilterOf(layer));
    if (!result)
        return std::unexpected(Error("Layer " + layer.name + ": " + std::string(result.error().Message())));
    return {};
}

// Draws the layer (its group picture, else its content) onto `target`; (ox, oy) is where the coordinates of the layer's parent box start.
std::expected<void, Error> DrawPrepared(GDImage& target, const Prepared& p, double ox, double oy)
{
    if (!p.drawn)
        return {};
    const GDPoint2D pivot{ox + p.place.left + p.place.pivotX, oy + p.place.top + p.place.pivotY};
    if (p.group)
        return DrawImage(target, *p.group,
                         GDRectF{ox + p.place.left + p.groupX, oy + p.place.top + p.groupY, static_cast<double>(p.group->width),
                                 static_cast<double>(p.group->height)},
                         p.place.rotation, pivot, p.place.opacity, *p.plan);
    const GDImage* image = p.content ? p.content.get() : p.solid.get();
    if (image == nullptr)
        return {};
    return DrawImage(target, *image, GDRectF{ox + p.place.left, oy + p.place.top, p.place.width, p.place.height}, p.place.rotation, pivot, p.place.opacity,
                     *p.plan);
}

void ComputeBounds(Prepared& p)
{
    double x = 0.0;
    double y = 0.0;
    double w = p.place.width;
    double h = p.place.height;
    if (p.group)
    {
        x = p.groupX;
        y = p.groupY;
        w = p.group->width;
        h = p.group->height;
    }
    const GDAffine2D m = LocalToParent(p.place);
    const GDPoint2D corners[4] = {m.Apply(x, y), m.Apply(x + w, y), m.Apply(x + w, y + h), m.Apply(x, y + h)};
    p.minX = p.maxX = corners[0].x;
    p.minY = p.maxY = corners[0].y;
    for (const GDPoint2D& c : corners)
    {
        p.minX = std::min(p.minX, c.x);
        p.maxX = std::max(p.maxX, c.x);
        p.minY = std::min(p.minY, c.y);
        p.maxY = std::max(p.maxY, c.y);
    }
}

std::vector<const MixLayerPlan*> ByZIndex(const std::vector<MixLayerPlan>& layers)
{
    std::vector<const MixLayerPlan*> order;
    order.reserve(layers.size());
    for (const MixLayerPlan& layer : layers)
        order.push_back(&layer);
    std::stable_sort(order.begin(), order.end(), [](const MixLayerPlan* a, const MixLayerPlan* b) { return a->layout.zIndex < b->layout.zIndex; });
    return order;
}

// Prepares a visible layer against its parent box; nullopt for a hidden one.
std::expected<std::optional<Prepared>, Error> Prepare(const MixLayerPlan& layer, double parentWidth, double parentHeight, Context& context)
{
    if (!layer.layout.visible)
        return std::optional<Prepared>();
    Prepared p;
    p.plan = &layer;
    const bool solidColour = layer.kind == MixLayerKind::SolidColor;
    auto content = LoadContent(layer, context);
    if (!content)
        return std::unexpected(content.error());
    p.content = *content;
    const double contentWidth = p.content ? p.content->width : 0.0;
    const double contentHeight = p.content ? p.content->height : 0.0;
    p.place = MixLayout::Place(layer.layout, contentWidth, contentHeight, solidColour, parentWidth, parentHeight);
    if (solidColour)
        p.solid = GDImageOps::Create(1, 1, layer.fill);

    for (const MixLayerPlan* child : ByZIndex(layer.children))
    {
        auto prepared = Prepare(*child, p.place.width, p.place.height, context);
        if (!prepared)
            return std::unexpected(prepared.error());
        if (*prepared)
            p.children.push_back(std::move(**prepared));
    }

    const bool ownDrawn = (p.content || p.solid) && p.place.width > 0.0 && p.place.height > 0.0;
    const bool childDrawn = std::any_of(p.children.begin(), p.children.end(), [](const Prepared& c) { return c.drawn; });
    if (childDrawn)
    {
        // Flatten the layer with its nested layers: a picture as large as the union of its box and what they occupy.
        double minX = 0.0;
        double minY = 0.0;
        double maxX = std::max(p.place.width, 0.0);
        double maxY = std::max(p.place.height, 0.0);
        for (const Prepared& child : p.children)
            if (child.drawn)
            {
                minX = std::min(minX, child.minX);
                minY = std::min(minY, child.minY);
                maxX = std::max(maxX, child.maxX);
                maxY = std::max(maxY, child.maxY);
            }
        const double x0 = std::floor(minX);
        const double y0 = std::floor(minY);
        const double x1 = std::ceil(maxX);
        const double y1 = std::ceil(maxY);
        const double width = x1 - x0;
        const double height = y1 - y0;
        if (!(width >= 1.0 && height >= 1.0) || width * height > static_cast<double>(context.options.maxGroupPixels))
            return std::unexpected(Error("Layer " + layer.name + ": the picture of the layer with its nested layers is too large (" + std::to_string(static_cast<long long>(std::min(width, 1e12))) + " x " +
                                         std::to_string(static_cast<long long>(std::min(height, 1e12))) + " pixels)"));
        p.group = GDImageOps::Create(static_cast<int>(width), static_cast<int>(height));
        if (!p.group)
            return std::unexpected(Error("Layer " + layer.name + ": the picture of the layer with its nested layers is too large"));
        if (ownDrawn)
        {
            const GDImage* image = p.content ? p.content.get() : p.solid.get();
            if (auto result = DrawImage(*p.group, *image, GDRectF{-x0, -y0, p.place.width, p.place.height}, 0.0, GDPoint2D{}, 1.0, layer); !result)
                return std::unexpected(result.error());
        }
        for (const Prepared& child : p.children)
            if (auto result = DrawPrepared(*p.group, child, -x0, -y0); !result)
                return std::unexpected(result.error());
        p.groupX = x0;
        p.groupY = y0;
        p.drawn = true;
    }
    else
        p.drawn = ownDrawn;
    ComputeBounds(p);
    return std::optional<Prepared>(std::move(p));
}

void Collect(const Prepared& p, const GDAffine2D& parentToCanvas, int depth, int parent, double parentRotation, std::vector<MixPlacedLayer>& out)
{
    const GDAffine2D m = GDAffine2D::Multiply(parentToCanvas, LocalToParent(p.place));
    MixPlacedLayer placed;
    placed.layerId = p.plan->id;
    placed.name = p.plan->name;
    placed.depth = depth;
    placed.parent = parent;
    placed.left = p.place.left;
    placed.top = p.place.top;
    placed.width = p.place.width;
    placed.height = p.place.height;
    placed.rotation = p.place.rotation;
    placed.pivotX = p.place.pivotX;
    placed.pivotY = p.place.pivotY;
    placed.corners[0] = m.Apply(0.0, 0.0);
    placed.corners[1] = m.Apply(p.place.width, 0.0);
    placed.corners[2] = m.Apply(p.place.width, p.place.height);
    placed.corners[3] = m.Apply(0.0, p.place.height);
    placed.totalRotation = parentRotation + p.place.rotation;
    placed.opacity = p.place.opacity;
    placed.drawn = p.drawn;
    const int index = static_cast<int>(out.size());
    out.push_back(std::move(placed));
    for (const Prepared& child : p.children)
        Collect(child, m, depth + 1, index, parentRotation + p.place.rotation, out);
}

} // namespace

std::expected<MixComposeResult, Error> MixCompositor::Compose(const MixPlan& plan, const MixComposeOptions& options)
{
    if (!plan.HasActiveLevel())
        return std::unexpected(Error(plan.WhyNoLevel()));
    return ComposeLevel(plan, plan.activeLevel, options);
}

std::expected<MixComposeResult, Error> MixCompositor::ComposeLevel(const MixPlan& plan, int levelIndex, const MixComposeOptions& options)
{
    if (levelIndex < 0 || static_cast<std::size_t>(levelIndex) >= plan.levels.size())
        return std::unexpected(Error("The mix has no such layout"));
    const MixLevelPlan& level = plan.levels[static_cast<std::size_t>(levelIndex)];
    if (!level.complete && !options.skipMissing)
        return std::unexpected(Error("The layout " + level.name + " is not complete"));
    if (level.canvasWidth < 1 || level.canvasHeight < 1)
        return std::unexpected(Error("The canvas of " + level.name + " is smaller than 1 pixel"));
    if (static_cast<std::uint64_t>(level.canvasWidth) * static_cast<std::uint64_t>(level.canvasHeight) > options.maxCanvasPixels)
        return std::unexpected(Error("The canvas of " + level.name + " is too large (" + std::to_string(level.canvasWidth) + " x " + std::to_string(level.canvasHeight) +
                                     " pixels)"));
    std::shared_ptr<GDImage> canvas = GDImageOps::Create(level.canvasWidth, level.canvasHeight);
    if (!canvas)
        return std::unexpected(Error("The canvas of " + level.name + " is too large"));

    Context context{options, {}, {}};
    std::vector<Prepared> prepared;
    for (const MixLayerPlan* layer : ByZIndex(level.layers))
    {
        auto result = Prepare(*layer, level.canvasWidth, level.canvasHeight, context);
        if (!result)
            return std::unexpected(result.error());
        if (*result)
            prepared.push_back(std::move(**result));
    }
    MixComposeResult out;
    out.level = levelIndex;
    for (const Prepared& p : prepared)
    {
        if (auto drawn = DrawPrepared(*canvas, p, 0.0, 0.0); !drawn)
            return std::unexpected(drawn.error());
        Collect(p, GDAffine2D{}, 0, -1, 0.0, out.layers);
    }
    out.image = std::move(canvas);
    out.warnings = std::move(context.warnings);
    return out;
}

} // namespace RetroManager
