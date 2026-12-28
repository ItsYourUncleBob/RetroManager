#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "Color.h"
#include "Data/RetroEnums.h"
#include "Imaging/MixLayout.h"
#include "Imaging/MixOperation.h"
#include "UniqueId.h"

namespace RetroManager
{

// Where the picture of a layer comes from, resolved for one game: plain data.
struct MixSourcePlan
{
    enum class Kind
    {
        // The layer has no source (a group layer, or a layer that was not given one).
        None,
        // A game media slot (ScraperGameMediaConfig or MixGameMediaSource) of the game.
        GameMedia,
        // A system media slot (ScraperSystemMediaConfig or MixSystemMediaSource) of the game's system.
        SystemMedia,
        // A ScraperStaticImageConfig.
        StaticImage,
        // A configuration that cannot feed a layer (its class is not a game, system or static image source).
        Unusable
    };

    Kind kind = Kind::None;
    // The id and name of the configuration that is the source.
    GenericData::UniqueId configId;
    std::string configName;
    // For messages: "Clear Logo Source" or "Clear Logo Source (no game)".
    std::string label;
    // The absolute path of the file when it exists, else empty.
    std::filesystem::path file;
    bool exists = false;
    // The identity of the file at the time the plan was made (for the staleness tag): size in bytes and modification time in seconds.
    std::uint64_t fileSize = 0;
    std::int64_t fileTime = 0;
    // Why there is no file: "no game", "no image scraped", ... (empty when there is one).
    std::string reason;
};

// One layer of a level, with its children.
struct MixLayerPlan
{
    GenericData::UniqueId id;
    std::string name;
    MixLayoutValues layout;
    MixLayerKind kind = MixLayerKind::Media;
    GenericData::Color fill{0, 0, 0, 255};
    TextureFilterMode filter = TextureFilterMode::Bilinear;
    std::vector<MixOperation> operations;
    MixSourcePlan source;
    // Nested layers, in tree order (the compositor sorts them by z index).
    std::vector<MixLayerPlan> children;
};

// The mix itself or one of its fallback layouts.
struct MixLevelPlan
{
    GenericData::UniqueId id;
    std::string name;
    int canvasWidth = 0;
    int canvasHeight = 0;
    // The layers of the level, in tree order.
    std::vector<MixLayerPlan> layers;
    // Every visible layer that has a source (nested layers included) has an existing file. Hidden layers, solid-colour layers and group
    // layers without a source never block.
    bool complete = false;
    // For an incomplete level: what is missing, "Logo: Clear Logo Source has no image".
    std::vector<std::string> missing;
};

// Everything the compositor needs to make the picture of one mix for one game (or for no game), made on the main thread from the model
// and then only read: it holds no pointer into the model, so it can be copied to a worker.
struct MixPlan
{
    // Levels: the mix first, then each MixImageFallback in order.
    std::vector<MixLevelPlan> levels;
    // The first complete level, or -1.
    int activeLevel = -1;
    GenericData::UniqueId mixId;
    std::string mixName;
    // The game and system the plan is for (empty when none).
    GenericData::UniqueId gameId;
    std::string gameName;
    std::string systemId;
    // Mistakes in the definition that make the result doubtful: a layer with more than one embedded source, a Media layer with neither a
    // source nor children, a canvas below 1 pixel, a missing mix.
    std::vector<std::string> warnings;

    [[nodiscard]] bool HasActiveLevel() const { return activeLevel >= 0; }
    [[nodiscard]] const MixLevelPlan* Active() const { return activeLevel >= 0 ? &levels[static_cast<std::size_t>(activeLevel)] : nullptr; }
    // "Marquee Mix for Example Quest has no complete level: Marquee Mix: Logo: Clear Logo Source has no image; No Marquee: ..." (empty when a level is active).
    [[nodiscard]] std::string WhyNoLevel() const;
};

} // namespace RetroManager
