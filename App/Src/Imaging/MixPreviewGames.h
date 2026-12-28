#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "GDDocument.h"
#include "UniqueId.h"

namespace RetroManager
{

class MixImage;
class MixPlanBuilder;

// A system that has scraped games, for the preview pickers of the mix editor.
struct MixPreviewSystem
{
    // The RetroSystem.
    GenericData::UniqueId systemId;
    // The system's name and its table id ("snes").
    std::string name;
    std::string tableId;
    std::size_t games = 0;
};

// One scraped game.
struct MixPreviewGame
{
    // The RetroGame.
    GenericData::UniqueId gameId;
    std::string name;
};

// Which game a mix is previewed for: the scraped games (the ScraperGame nodes), by system. No UI.
class MixPreviewGames
{
public:
    MixPreviewGames() = delete;

    // How many games the initial choice looks at at most (each costs one plan).
    static constexpr std::size_t MaxInitialScan = 2000;

    // The systems that have at least one scraped game whose RetroGame is in the project, in project order.
    [[nodiscard]] static std::vector<MixPreviewSystem> Systems(const GenericData::GDDocument& document);
    // The scraped games of a RetroSystem, in the order of the scraped data.
    [[nodiscard]] static std::vector<MixPreviewGame> GamesOf(const GenericData::GDDocument& document, const GenericData::UniqueId& systemId);
    // The RetroSystem that owns a RetroGame; null when it is not in a system.
    [[nodiscard]] static GenericData::UniqueId SystemOf(const GenericData::GDDocument& document, const GenericData::UniqueId& gameId);
    // The first scraped game (systems in project order) for which `mix` has a complete level; else the first scraped game; null when there is none.
    // At most MaxInitialScan games are tried.
    [[nodiscard]] static GenericData::UniqueId InitialGame(const GenericData::GDDocument& document, MixPlanBuilder& builder, const MixImage& mix);
    // The game before / after `current` in the list (not wrapping); `current` that is not in the list gives the first game for Next and the last for
    // Previous. Null when the list is empty or there is no neighbour.
    [[nodiscard]] static GenericData::UniqueId Neighbour(const std::vector<MixPreviewGame>& games, const GenericData::UniqueId& current, bool next);
};

} // namespace RetroManager
