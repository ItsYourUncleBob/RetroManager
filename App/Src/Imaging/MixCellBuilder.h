#pragma once

#include <vector>

#include "Imaging/MixCell.h"

namespace RetroManager
{

class MixIndexCache;
class MixPlanBuilder;
class RetroGame;

// Makes the mix cells of the Media tab for a game: one per ScraperGameMixConfig that applies to the game's system (an output with a tag, or a
// configuration without a tag whose mix feeds another mix), in configuration order. Main thread: it reads the model and the files and changes
// nothing. The state of an output comes from MixGenerator::Query, so it says exactly what a Stale regeneration would do.
class MixCellBuilder
{
public:
    MixCellBuilder() = delete;

    [[nodiscard]] static std::vector<MixCell> Build(MixPlanBuilder& builder, MixIndexCache& indexes, const RetroGame& game);
};

} // namespace RetroManager
