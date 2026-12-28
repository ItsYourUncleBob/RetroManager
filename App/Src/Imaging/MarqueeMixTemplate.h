#pragma once

#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include "Error.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "UniqueId.h"

namespace RetroManager
{

// What "Add Marquee Mix" did.
struct MarqueeMixResult
{
    // The mix and (when it was added) its configuration.
    GenericData::UniqueId mixId;
    GenericData::UniqueId configId;
    std::string mixName;
    std::string configName;
    // The ScraperGameConfig the configuration went into, when it did.
    std::string gameConfigName;
    // The configuration was not added because the tag was published already (the name of the one that publishes it), or because the project has no
    // ScraperGameConfig.
    bool configAdded = false;
    // What the person should know (one line each): the tag exists already, which configuration was chosen, a project with none.
    std::vector<std::string> notes;
};

// The marquee mix of the old tool as a starting point (plan 5.7, stage 8): a project gets, in ONE undo step ("Add Marquee Mix"),
//
//   Mixes > Media Sources:   "Marquee Source"  MixGameMediaSource, Marquee, Source PixelcadeOnly, fallback: a scraped Marquee (Source Any)
//                            "Logo Source"     MixGameMediaSource, ClearLogo, fallbacks: WheelCarbon, WheelSteel (a sample: edit them)
//                            "Fan Art Source"  MixGameMediaSource, FanartBackground, fallback: Screenshot
//   Mixes:                   "Marquee Mix"     MixImage 1920 x 360
//                              layer "Marquee"  the Marquee Source, Stretch to 1920 x 360
//                              fallback "Logo over fan art" 1920 x 360
//                                layer "Background"  the Fan Art Source: ImageResize (Uniform, width 1920), ImageClip (Center, 1920 x 360)
//                                layer "Shade"       a black SolidColor layer, 35% opaque, over the whole canvas
//                                layer "Logo"        the Logo Source, FitWithin 1500 x 300, centred
//                              fallback "Logo over colour" 1920 x 360
//                                layer "Background"  a dark neutral SolidColor layer over the whole canvas
//                                layer "Logo"        the Logo Source, FitWithin 1500 x 300, centred
//   a ScraperGameConfig:     "Marquee"         ScraperGameMixConfig, OutputTag "marquee", Mix = "Marquee Mix"
//
// Names that exist already get a number ("Marquee Source 2"). The configuration goes into the first ScraperGameConfig of the project (in configuration
// order; the notes say which); a project with none gets no configuration (and the note says so). When a ScraperGameMixConfig already publishes the tag
// "marquee" no second one is added (two outputs for one file would clash), and the note names the one that does. Main thread; changes the project
// through the command stack only.
class MarqueeMixTemplate
{
public:
    MarqueeMixTemplate() = delete;

    static constexpr std::string_view OutputTag = "marquee";
    static constexpr int CanvasWidth = 1920;
    static constexpr int CanvasHeight = 360;

    [[nodiscard]] static std::expected<MarqueeMixResult, GenericData::Error> Add(GenericData::GDDocument& document, GenericData::GDCommandStack& stack);
};

} // namespace RetroManager
