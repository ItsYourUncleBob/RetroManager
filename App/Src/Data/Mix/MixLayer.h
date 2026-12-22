#pragma once

#include "Data/Mix/MixDisplay.h"
#include "Data/Mix/MixTransform.h"
#include "Data/RetroEnums.h"
#include "Data/Scraper/ScraperMediaConfig.h"
#include "Data/RetroDataBase.h"

namespace RetroManager
{

// One layer of a mix. A layer draws either the media it refers to (Kind Media) or a solid colour (Kind SolidColor, plan 5.7: a
// layer without media, for example the colour behind a marquee). The layer's own box is placed by its Transform component and
// shown or hidden by its Display component. Children are nested layers, image operations applied in order to the loaded image,
// and sources embedded in the layer (used when MediaConfig is empty).
class MixLayer : public GDItem
{
    GD_CLASS(MixLayer, GDItem)
    GD_CLASS_DISPLAY_NAME("Mix Layer")
    GD_CLASS_ICON("layers")
    GD_REQUIRED_COMPONENT(MixTransform, Transform)
    GD_REQUIRED_COMPONENT(MixDisplay, Display)
    GD_ALLOWED_CHILDREN(MixLayer, ImageClip, ImageResize, ImageTransform, MixGameMediaSource, MixSystemMediaSource)

    GD_PROPERTY(MixLayerKind, Kind, MixLayerKind::Media)
    GD_ATTR_GROUP(Kind, "Layer")
    GD_ATTR_TOOLTIP(Kind, "Media: the layer shows the media it refers to. SolidColor: the layer is filled with FillColor and needs no media.")
    GD_PROPERTY(Color, FillColor, (Color{0, 0, 0, 255}))
    GD_ATTR_GROUP(FillColor, "Layer")
    GD_ATTR_TOOLTIP(FillColor, "The colour of a SolidColor layer (its box is set by the Transform component). Not used by a Media layer.")
    GD_REFERENCE(ScraperMediaConfig, MediaConfig)
    GD_ATTR_GROUP(MediaConfig, "Layer")
    GD_ATTR_TOOLTIP(MediaConfig, "The scrapeable or static media config this layer's content comes from -- a game media config, a system media config or a static image config.")
    GD_PROPERTY(TextureFilterMode, TextureFilter, TextureFilterMode::Bilinear)
    GD_ATTR_GROUP(TextureFilter, "Layer")
    GD_ATTR_TOOLTIP(TextureFilter, "How this layer's own content and any composited child content is filtered when scaled. Bilinear: smooth, good for normal hi-res art. Nearest: no interpolation, keeps pixel-art / low-resolution retro screenshots crisp instead of blurry.")

public:
    MixLayer();
    ~MixLayer() override;
};

} // namespace RetroManager
