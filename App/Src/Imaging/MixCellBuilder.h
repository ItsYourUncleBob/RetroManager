#pragma once

#include <vector>

#include "Imaging/MixCell.h"

namespace RetroManager
{

class MixPlanBuilder;
class RetroGame;

// Makes the mix cells of the Media tab for a game: one per ScraperGameMixConfig that applies to the game's system (an output with a tag, or a
// configuration without a tag whose mix feeds another mix), in configuration order. Main thread: it reads the model and changes nothing. Every cell
// carries the plan its picture is composed from and the tag of that plan (the key of the picture in the thumbnail cache); no file is looked at.
class MixCellBuilder
{
public:
    MixCellBuilder() = delete;

    [[nodiscard]] static std::vector<MixCell> Build(MixPlanBuilder& builder, const RetroGame& game);
};

} // namespace RetroManager
