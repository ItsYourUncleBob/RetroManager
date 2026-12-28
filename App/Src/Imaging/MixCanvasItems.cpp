#include "Imaging/MixCanvasItems.h"

#include <cmath>
#include <fstream>
#include <unordered_map>

#include "Scraper/Scrape/ImageSizeProbe.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

constexpr double Pi = 3.14159265358979323846;

// What a layer tells its children.
struct BoxInfo
{
    double width = 0.0;
    double height = 0.0;
    double canvasX = 0.0;
    double canvasY = 0.0;
    double totalRotation = 0.0;
    bool topLevel = true;
    bool hidden = false;

    [[nodiscard]] bool Unrotated() const { return std::abs(totalRotation) < 1e-9; }
};

struct Maker
{
    const MixLevelPlan& level;
    std::unordered_map<UniqueId, const MixLayerPlan*> plans;
    std::unordered_map<UniqueId, BoxInfo> infos;
    MixCanvasItemSet& out;
    std::vector<MixCanvasItem> hiddenItems;
    std::vector<MixLayerGeometry> hiddenLayers;
};

void Index(Maker& maker, const std::vector<MixLayerPlan>& layers)
{
    for (const MixLayerPlan& layer : layers)
    {
        maker.plans[layer.id] = &layer;
        Index(maker, layer.children);
    }
}

MixLayerGeometry GeometryFor(const MixLayerPlan& plan, const BoxInfo& parent)
{
    MixLayerGeometry g;
    g.layerId = plan.id;
    g.name = plan.name;
    g.values = plan.layout;
    g.solidColour = plan.kind == MixLayerKind::SolidColor;
    g.parentWidth = parent.width;
    g.parentHeight = parent.height;
    g.parentCanvasX = parent.canvasX;
    g.parentCanvasY = parent.canvasY;
    g.topLevel = parent.topLevel;
    g.editable = parent.topLevel || (parent.Unrotated() && !parent.hidden);
    if (!g.editable)
        g.reason = parent.hidden ? "an ancestor is hidden" : "an ancestor is rotated";
    return g;
}

// The size of the picture in a file (its header); 0 x 0 when it cannot be read.
void ProbeSize(const std::filesystem::path& file, double& width, double& height)
{
    width = 0.0;
    height = 0.0;
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return;
    std::string prefix(65536, '\0');
    in.read(prefix.data(), static_cast<std::streamsize>(prefix.size()));
    prefix.resize(static_cast<std::size_t>(in.gcount()));
    if (const auto size = ImageSizeProbe::Probe(prefix))
    {
        width = size->width;
        height = size->height;
    }
}

void Walk(Maker& maker, const std::vector<MixLayerPlan>& layers, const BoxInfo& parent)
{
    for (const MixLayerPlan& plan : layers)
    {
        auto known = maker.infos.find(plan.id);
        if (known != maker.infos.end())
        {
            Walk(maker, plan.children, known->second);
            continue;
        }
        // Not placed by the compositor: hidden, or inside a hidden layer.
        double contentWidth = 0.0;
        double contentHeight = 0.0;
        if (plan.source.exists)
            ProbeSize(plan.source.file, contentWidth, contentHeight);
        const MixPlacement placed =
            MixLayout::Place(plan.layout, contentWidth, contentHeight, plan.kind == MixLayerKind::SolidColor, parent.width, parent.height);
        BoxInfo info;
        info.width = placed.width;
        info.height = placed.height;
        info.canvasX = parent.canvasX + placed.left;
        info.canvasY = parent.canvasY + placed.top;
        info.totalRotation = parent.totalRotation + placed.rotation;
        info.topLevel = false;
        info.hidden = true;
        maker.infos[plan.id] = info;
        MixLayerGeometry g = GeometryFor(plan, parent);
        g.hidden = true;
        g.boxWidth = placed.width;
        g.boxHeight = placed.height;
        if (placed.width > 0.0 && placed.height > 0.0)
        {
            MixCanvasItem item;
            item.id = plan.id.Bits();
            item.name = plan.name;
            item.x = info.canvasX;
            item.y = info.canvasY;
            item.width = placed.width;
            item.height = placed.height;
            item.rotation = info.totalRotation;
            item.pivotX = plan.layout.originX;
            item.pivotY = plan.layout.originY;
            item.movable = item.resizable = item.rotatable = false;
            item.drawn = false;
            maker.hiddenItems.push_back(std::move(item));
            maker.hiddenLayers.push_back(std::move(g));
        }
        Walk(maker, plan.children, info);
    }
}

} // namespace

const MixLayerGeometry* MixCanvasItemSet::GeometryOf(std::uint64_t id) const
{
    for (std::size_t i = 0; i < items.size(); ++i)
        if (items[i].id == id)
            return &layers[i];
    return nullptr;
}

const MixCanvasItem* MixCanvasItemSet::ItemOf(std::uint64_t id) const
{
    for (const MixCanvasItem& item : items)
        if (item.id == id)
            return &item;
    return nullptr;
}

MixCanvasItemSet MixCanvasItems::Build(const MixLevelPlan& level, const MixComposeResult& result)
{
    MixCanvasItemSet out;
    Maker maker{level, {}, {}, out, {}, {}};
    Index(maker, level.layers);

    BoxInfo canvas;
    canvas.width = level.canvasWidth;
    canvas.height = level.canvasHeight;

    std::vector<BoxInfo> placedInfos;
    placedInfos.reserve(result.layers.size());
    std::vector<MixCanvasItem> items;
    std::vector<MixLayerGeometry> layers;
    for (const MixPlacedLayer& placed : result.layers)
    {
        const auto plan = maker.plans.find(placed.layerId);
        const BoxInfo parent = placed.parent >= 0 && static_cast<std::size_t>(placed.parent) < placedInfos.size()
                                   ? placedInfos[static_cast<std::size_t>(placed.parent)]
                                   : canvas;
        // The box as an unrotated rectangle about its pivot: the rotation of the corners is the total rotation; the pivot is the centre of the corners
        // moved by the pivot's offset from the box centre, turned by that rotation.
        const double angle = placed.totalRotation * Pi / 180.0;
        const double c = std::cos(angle);
        const double s = std::sin(angle);
        const double centreX = (placed.corners[0].x + placed.corners[2].x) * 0.5;
        const double centreY = (placed.corners[0].y + placed.corners[2].y) * 0.5;
        const double offsetX = placed.pivotX - placed.width * 0.5;
        const double offsetY = placed.pivotY - placed.height * 0.5;
        const double pivotCanvasX = centreX + offsetX * c - offsetY * s;
        const double pivotCanvasY = centreY + offsetX * s + offsetY * c;

        BoxInfo info;
        info.width = placed.width;
        info.height = placed.height;
        info.canvasX = pivotCanvasX - placed.pivotX;
        info.canvasY = pivotCanvasY - placed.pivotY;
        info.totalRotation = placed.totalRotation;
        info.topLevel = false;
        info.hidden = false;
        placedInfos.push_back(info);
        maker.infos[placed.layerId] = info;
        if (plan == maker.plans.end())
            continue;
        const MixLayerPlan& layerPlan = *plan->second;
        MixLayerGeometry g = GeometryFor(layerPlan, parent);
        g.boxWidth = placed.width;
        g.boxHeight = placed.height;
        if (!(placed.width > 0.0 && placed.height > 0.0))
        {
            out.empty.push_back(layerPlan.name);
            continue;
        }
        MixCanvasItem item;
        item.id = placed.layerId.Bits();
        item.name = layerPlan.name;
        item.x = info.canvasX;
        item.y = info.canvasY;
        item.width = placed.width;
        item.height = placed.height;
        item.rotation = placed.totalRotation;
        item.pivotX = placed.pivotX / placed.width;
        item.pivotY = placed.pivotY / placed.height;
        item.drawn = placed.drawn;
        item.movable = item.resizable = item.rotatable = g.editable;
        if (!g.editable)
            out.fixed.push_back(layerPlan.name + ": " + g.reason + ", so it cannot be dragged here");
        items.push_back(std::move(item));
        layers.push_back(std::move(g));
    }

    Walk(maker, level.layers, canvas);
    out.items = std::move(maker.hiddenItems);
    out.layers = std::move(maker.hiddenLayers);
    for (std::size_t i = 0; i < items.size(); ++i)
    {
        out.items.push_back(std::move(items[i]));
        out.layers.push_back(std::move(layers[i]));
    }
    return out;
}

} // namespace RetroManager
