#pragma once

#include <memory>
#include <string>

#include "Imaging/MixPlan.h"
#include "UniqueId.h"

namespace RetroManager
{

// What a mix cell of the Media tab says about one ScraperGameMixConfig for one game. The picture is never read from a file: it is composed from the
// plan where it is shown.
enum class MixCellState
{
    // A layout of the mix is complete for the game: the picture is composed from the plan; the level text says which layout.
    Picture,
    // No layout of the mix is complete for the game (or the configuration has no Mix): there is no picture.
    CannotBuild,
    // The configuration has no output tag: its mix only feeds another mix (the picture is shown when the mix has a plan).
    Feeds
};

// One mix cell, plain data (no pointer into the model).
struct MixCell
{
    GenericData::UniqueId configId;
    GenericData::UniqueId mixId;
    GenericData::UniqueId gameId;
    std::string configName;
    std::string mixName;
    std::string outputTag;
    MixCellState state = MixCellState::Picture;
    // "Marquee Mix" or "fallback: Plain" (the level that applies); empty for a cell that cannot be built.
    std::string levelText;
    // The labels of what is missing ("Logo, Background"), for a cell that cannot be built.
    std::string missingText;
    // Why the cell cannot be built when it is not a missing layer ("the configuration has no Mix"), else empty.
    std::string problem;
    // The staleness tag now (MixTag); empty when no layout is complete. It is the key of the picture in the thumbnail cache.
    std::string tag;
    // The plan the picture is made from (the active level); null when nothing can be built.
    std::shared_ptr<const MixPlan> plan;
    // The full reason of a cell that cannot be built (MixPlan::WhyNoLevel).
    std::string whyNot;

    // "Marquee (mix: Marquee Mix)": the slot's own name and the mix.
    [[nodiscard]] std::string Label() const;
    // The second line: the level ("Marquee Mix", "fallback: Plain"), "Feeds another mix - Marquee Mix", or "Cannot be built: missing Logo".
    [[nodiscard]] std::string StateLine() const;
    // The tooltip: the full reason, and for a mix without an output tag what that means.
    [[nodiscard]] std::string ToolTip() const;
    // True when a picture can be shown (the cell has a plan).
    [[nodiscard]] bool HasPicture() const { return plan != nullptr; }
};

} // namespace RetroManager
