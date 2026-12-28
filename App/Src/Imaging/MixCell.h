#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "Imaging/MixPlan.h"
#include "UniqueId.h"

namespace RetroManager
{

// What a mix cell of the Media tab says about one ScraperGameMixConfig for one game.
enum class MixCellState
{
    // An output whose picture file is not there.
    NotGenerated,
    // The picture file is there and was made from what the game has now.
    Generated,
    // The picture file is there but what it was made from has changed (or it was not made by this version).
    Stale,
    // No layout of the mix is complete for the game (or the output cannot exist): nothing can be shown or made.
    CannotBuild,
    // The configuration has no output tag: its mix only feeds another mix, so no file is ever made.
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
    MixCellState state = MixCellState::NotGenerated;
    // "Marquee Mix" or "fallback: Plain" (the level that applies); empty for a cell that cannot be built.
    std::string levelText;
    // The labels of what is missing ("Logo, Background"), for a cell that cannot be built.
    std::string missingText;
    // Why an output cannot exist ("the game has no ROM path"), else empty.
    std::string problem;
    // The generated file (absolute) and the same relative to the project folder, with '/'; empty when the output cannot exist.
    std::filesystem::path outputFile;
    std::string outputRelative;
    // The staleness tag now; empty when no layout is complete.
    std::string tag;
    // The generated file is there and current: the thumbnail is that file.
    bool fileCurrent = false;
    // The game has no scraped node: nothing is generated for it until it is scraped.
    bool notScraped = false;
    // The plan the picture is made from (the active level); null when nothing can be built.
    std::shared_ptr<const MixPlan> plan;
    // The full reason of a cell that cannot be built (MixPlan::WhyNoLevel).
    std::string whyNot;

    // "Marquee (mix: Marquee Mix)": the slot's own name and the mix.
    [[nodiscard]] std::string Label() const;
    // The second line: "Generated", "Stale", "Not generated", "Feeds another mix" and the level, or "Cannot be built: missing Logo".
    [[nodiscard]] std::string StateLine() const;
    // The tooltip: the full reason and the output path relative to the project.
    [[nodiscard]] std::string ToolTip() const;
    // True when a picture can be shown (the cell has a plan).
    [[nodiscard]] bool HasPicture() const { return plan != nullptr; }
};

} // namespace RetroManager
