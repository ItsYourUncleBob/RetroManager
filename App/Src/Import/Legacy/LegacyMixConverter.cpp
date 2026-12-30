#include "Import/Legacy/LegacyMixConverter.h"

#include "Data/Mix/ImageClip.h"
#include "Data/Mix/ImageResize.h"
#include "Data/Mix/ImageTransform.h"
#include "Data/Mix/MixImage.h"
#include "Data/Mix/MixImageFallback.h"
#include "Data/Mix/ScraperStaticImageConfig.h"
#include "Import/Legacy/LegacyEnums.h"
#include "Import/Legacy/LegacyMediaConverter.h"
#include "Import/Legacy/LegacyTree.h"
#include "Import/Legacy/LegacyValues.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

Vector2 Point(const LegacyObject& old, std::string_view key, Vector2 fallback)
{
    return LegacyValues::Point(old.Find(key)).value_or(fallback);
}

void ApplyComponents(LegacyContext& context, const LegacyObject& old, MixLayer& layer)
{
    for (const LegacyObject& component : old.components)
    {
        context.report.Converted(component.type);
        if (component.type == "GDETransformComponent" && layer.Transform() != nullptr)
        {
            MixTransform& t = *layer.Transform();
            t.SetPos(Point(component, "Pos", Vector2()));
            t.SetAnchor(Point(component, "Anchor", Vector2()));
            t.SetOrigin(Point(component, "Origin", Vector2()));
            t.SetRotation(LegacyValues::Float(component.Find("Rotation"), 0.0f));
            t.SetScale(Point(component, "Scale", Vector2{1.0f, 1.0f}));
            if (const auto mode = LegacyEnums::Parse("SizeFitMode", component.Find("SizeMode")))
                t.SetSizeMode(static_cast<SizeFitMode>(*mode));
            t.SetFitSize(Point(component, "FitSize", Vector2()));
        }
        else if (component.type == "GDEDisplayComponent" && layer.Display() != nullptr)
        {
            MixDisplay& d = *layer.Display();
            d.SetVisible(LegacyValues::Bool(component.Find("Visible"), true));
            d.SetOpacity(LegacyValues::Float(component.Find("Opacity"), 1.0f));
            d.SetZIndex(LegacyValues::Float(component.Find("ZIndex"), 0.0f));
        }
    }
}

void ConvertLayer(LegacyContext& context, const LegacyObject& old, GDItem& parent);

void ConvertLayerChild(LegacyContext& context, const LegacyObject& child, GDItem& layer)
{
    LegacyReport& report = context.report;
    if (child.type == "MixLayer")
        ConvertLayer(context, child, layer);
    else if (child.type == "GDEImageClip")
    {
        auto* clip = LegacyTree::Make<ImageClip>(layer, child.name, "Clip", report, child.type);
        if (clip == nullptr)
            return;
        if (const auto anchor = LegacyEnums::Parse("ClipAnchor", child.Find("Anchor")))
            clip->SetAnchor(static_cast<ClipAnchor>(*anchor));
        clip->SetSize(Point(child, "Size", Vector2()));
        report.Converted(child.type);
    }
    else if (child.type == "GDEImageResize")
    {
        auto* resize = LegacyTree::Make<ImageResize>(layer, child.name, "Resize", report, child.type);
        if (resize == nullptr)
            return;
        if (const auto method = LegacyEnums::Parse("ResizeMethod", child.Find("Method")))
            resize->SetMethod(static_cast<ResizeMethod>(*method));
        resize->SetTargetWidth(LegacyValues::Int(child.Find("TargetWidth"), 0));
        resize->SetTargetHeight(LegacyValues::Int(child.Find("TargetHeight"), 0));
        resize->SetScaleWidth(LegacyValues::Float(child.Find("ScaleWidth"), 0.0f));
        resize->SetScaleHeight(LegacyValues::Float(child.Find("ScaleHeight"), 0.0f));
        report.Converted(child.type);
    }
    else if (child.type == "GDEImageTransform")
    {
        auto* transform = LegacyTree::Make<ImageTransform>(layer, child.name, "Transform", report, child.type);
        if (transform == nullptr)
            return;
        transform->SetTranslation(Point(child, "Translation", Vector2()));
        transform->SetRotation(LegacyValues::Float(child.Find("Rotation"), 0.0f));
        report.Converted(child.type);
    }
    else
        (void)LegacyMediaConverter::Convert(context, child, layer);
}

void ConvertLayer(LegacyContext& context, const LegacyObject& old, GDItem& parent)
{
    auto* layer = LegacyTree::Make<MixLayer>(parent, old.name, "Layer", context.report, old.type);
    if (layer == nullptr)
        return;
    context.report.Converted(old.type);
    if (const auto filter = LegacyEnums::Parse("TextureFilterMode", old.Find("TextureFilter")))
        layer->SetTextureFilter(static_cast<TextureFilterMode>(*filter));
    if (const std::uint64_t mediaId = LegacyValues::Id(old.Find("MediaConfig")); mediaId != 0)
        context.layerMediaRefs.emplace_back(layer, mediaId);
    ApplyComponents(context, old, *layer);
    for (const LegacyObject& child : old.children)
        ConvertLayerChild(context, child, *layer);
}

template <class Canvas>
void ConvertCanvas(LegacyContext& context, const LegacyObject& old, Canvas& canvas)
{
    canvas.SetCanvasPixelSize(Point(old, "CanvasPixelSize", Vector2{1024.0f, 1024.0f}));
    for (const LegacyObject& child : old.children)
    {
        if (child.type == "MixLayer")
            ConvertLayer(context, child, canvas);
        else if (child.type == "MixImageFallback")
        {
            auto* fallback = LegacyTree::Make<MixImageFallback>(canvas, child.name, "Fallback", context.report, child.type);
            if (fallback == nullptr)
                continue;
            context.report.Converted(child.type);
            fallback->SetCanvasPixelSize(Point(child, "CanvasPixelSize", Vector2{1024.0f, 1024.0f}));
            for (const LegacyObject& layer : child.children)
            {
                if (layer.type == "MixLayer")
                    ConvertLayer(context, layer, *fallback);
                else
                    LegacyMediaConverter::SkipTree(context, layer, "the new project has no place for it here");
            }
        }
        else
            LegacyMediaConverter::SkipTree(context, child, "the new project has no place for it here");
    }
}

} // namespace

void LegacyMixConverter::Convert(LegacyContext& context, const std::vector<LegacyObject>& mixes)
{
    for (const LegacyObject& data : mixes)
    {
        context.report.Converted(data.type);
        for (const LegacyObject& child : data.children)
        {
            if (child.type == "MixImage")
            {
                auto* image = LegacyTree::Make<MixImage>(*context.mixData, child.name, "Mix", context.report, child.type);
                if (image == nullptr)
                    continue;
                context.report.Converted(child.type);
                if (child.id != 0)
                    context.mixIds[child.id] = image->Id();
                ConvertCanvas(context, child, *image);
            }
            else if (child.type == "RetroScraperStaticImageConfig")
            {
                auto* fixed = LegacyTree::Make<ScraperStaticImageConfig>(*context.mixData, child.name, "Static Image", context.report, child.type);
                if (fixed == nullptr)
                    continue;
                fixed->SetImagePath(LegacyValues::Text(child.Find("ImagePath")));
                if (child.id != 0)
                    context.configIds[child.id] = fixed->Id();
                context.report.Converted(child.type);
            }
            else if (child.type == "MixMediaSources")
            {
                context.report.Converted(child.type);
                for (const LegacyObject& source : child.children)
                    (void)LegacyMediaConverter::Convert(context, source, *context.mixSources);
            }
            else
                LegacyMediaConverter::SkipTree(context, child, "the new project has no place for it here");
        }
    }
}

} // namespace RetroManager
