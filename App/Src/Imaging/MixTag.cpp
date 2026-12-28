#include "Imaging/MixTag.h"

#include <cstdio>

#include "Path.h"
#include "Sha1.h"

namespace RetroManager
{

namespace
{

void Number(std::string& text, double value)
{
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%.9g", value);
    text += buffer;
    text += ',';
}

void Whole(std::string& text, long long value)
{
    text += std::to_string(value);
    text += ',';
}

void Operation(std::string& text, const MixOperation& op)
{
    text += "op:";
    Whole(text, static_cast<int>(op.kind));
    switch (op.kind)
    {
    case MixOperation::Kind::Clip:
        Whole(text, static_cast<int>(op.clipAnchor));
        Number(text, op.clipWidth);
        Number(text, op.clipHeight);
        break;
    case MixOperation::Kind::Resize:
        Whole(text, static_cast<int>(op.method));
        Whole(text, op.targetWidth);
        Whole(text, op.targetHeight);
        Number(text, op.scaleWidth);
        Number(text, op.scaleHeight);
        break;
    case MixOperation::Kind::Transform:
        Number(text, op.translateX);
        Number(text, op.translateY);
        Number(text, op.rotation);
        break;
    }
    text += ';';
}

void Layer(std::string& text, const MixLayerPlan& layer)
{
    if (!layer.layout.visible)
    {
        text += "[hidden]";
        return;
    }
    const MixLayoutValues& v = layer.layout;
    text += '[';
    Number(text, v.posX);
    Number(text, v.posY);
    Number(text, v.anchorX);
    Number(text, v.anchorY);
    Number(text, v.originX);
    Number(text, v.originY);
    Number(text, v.rotation);
    Number(text, v.scaleX);
    Number(text, v.scaleY);
    Whole(text, static_cast<int>(v.sizeMode));
    Number(text, v.fitWidth);
    Number(text, v.fitHeight);
    Number(text, v.opacity);
    Number(text, v.zIndex);
    Whole(text, static_cast<int>(layer.kind));
    if (layer.kind == MixLayerKind::SolidColor)
    {
        Whole(text, layer.fill.r);
        Whole(text, layer.fill.g);
        Whole(text, layer.fill.b);
        Whole(text, layer.fill.a);
    }
    Whole(text, static_cast<int>(layer.filter));
    if (layer.kind == MixLayerKind::Media)
    {
        for (const MixOperation& op : layer.operations)
            Operation(text, op);
        if (layer.source.kind != MixSourcePlan::Kind::None)
        {
            text += "src:";
            text += GenericData::Path::ToUtf8(layer.source.file);
            text += ',';
            Whole(text, static_cast<long long>(layer.source.fileSize));
            Whole(text, layer.source.fileTime);
        }
    }
    text += '{';
    for (const MixLayerPlan& child : layer.children)
        Layer(text, child);
    text += "}]";
}

} // namespace

std::string MixTag::Describe(const MixPlan& plan)
{
    const MixLevelPlan* level = plan.Active();
    if (level == nullptr)
        return {};
    std::string text = "MixTag/" + std::to_string(FormatVersion) + "\nlevel=" + std::to_string(plan.activeLevel) + "\ncanvas=" + std::to_string(level->canvasWidth) +
                       "x" + std::to_string(level->canvasHeight) + "\n";
    for (const MixLayerPlan& layer : level->layers)
        Layer(text, layer);
    return text;
}

std::string MixTag::Compute(const MixPlan& plan)
{
    const std::string text = Describe(plan);
    if (text.empty())
        return {};
    GenericData::Sha1 sha;
    sha.Update(std::string_view(text));
    return sha.FinalHex();
}

} // namespace RetroManager
