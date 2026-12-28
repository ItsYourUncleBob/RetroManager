#pragma once

#include <filesystem>
#include <vector>

#include "GDDocument.h"
#include "Imaging/MixPlan.h"
#include "Scraper/Media/MediaFileCheck.h"
#include "Scraper/Media/ScrapedSlotResolver.h"

namespace RetroManager
{

class MixCanvas;
class MixImage;
class MixLayer;
class RetroGame;
class RetroSystem;
class ScraperGame;
class ScraperGameMixConfig;
class ScraperSystem;

// Makes the MixPlan of a mix for a game from the model (a snapshot: the plan holds no pointers into the model). MAIN THREAD ONLY: it reads the
// document and the files on disk, and changes nothing.
//
// What a layer shows is resolved with the code of the Media tab (ScrapedSlotResolver::ResolveGameSource / ResolveSystemSource), so a layer
// has an image exactly when the mix input cell of the Media tab has one. A layer's source is its first embedded MixGameMediaSource /
// MixSystemMediaSource child; when it has none, the configuration its MediaConfig refers to (a game or mix game source, a system or mix
// system source, or a ScraperStaticImageConfig).
//
// A builder keeps what it learned of the scraper configuration and the scraped games (the resolver's tables), so building the plans of
// thousands of games with one builder is cheap. After the configuration or the set of scraped nodes changes, call Refresh() (or make a new
// builder).
class MixPlanBuilder
{
public:
    // `files` may be null (an uncached check of the builder's own); it must outlive the builder.
    explicit MixPlanBuilder(const GenericData::GDDocument& document, MediaFileCheck* files = nullptr);

    void Refresh();

    // The plan of `mix` for `game` (null: no game, only system and static sources can resolve) in `system` (null: the game's system). The
    // active level is the first complete one.
    [[nodiscard]] MixPlan Build(const MixImage& mix, const RetroGame* game, const RetroSystem* system = nullptr);
    // The plan of the mix of a ScraperGameMixConfig for a scraped game; a missing mix is a plan without levels and with a warning.
    [[nodiscard]] MixPlan Build(const ScraperGameMixConfig& config, const ScraperGame& game);
    // The plan of one level only (the mix itself when `level` is the MixImage, else one of its fallbacks), for an editor that shows the level
    // of the selected tree item. The plan has that one level; it is the active one when it is complete.
    [[nodiscard]] MixPlan BuildLevel(const MixImage& mix, const GenericData::UniqueId& levelId, const RetroGame* game, const RetroSystem* system = nullptr);

    // The placement values of a layer as they are in the model now (an editor reads them again before it writes a drag back).
    [[nodiscard]] static MixLayoutValues LayoutOf(const MixLayer& layer);

    // The folder of the project file (where relative static image paths start); empty for a document that was never saved.
    [[nodiscard]] std::filesystem::path ProjectFolder() const;
    // What a reference of the model points at, found by its id (the pointer of a reference that was made in memory may not be filled in).
    [[nodiscard]] const RetroGame* GameOf(const ScraperGame& scraped) const;
    [[nodiscard]] const RetroSystem* SystemOf(const ScraperSystem& scraped) const;
    [[nodiscard]] const MixImage* MixOf(const ScraperGameMixConfig& config) const;
    [[nodiscard]] ScrapedSlotResolver& Resolver() { return m_resolver; }
    [[nodiscard]] const GenericData::GDDocument& Document() const { return m_document; }

private:
    struct Context;

    MixLevelPlan BuildLevelPlan(const MixCanvas& level, const Context& context, MixPlan& plan);
    MixLayerPlan BuildLayer(const MixLayer& layer, const Context& context, MixLevelPlan& level, MixPlan& plan);
    MixSourcePlan ResolveSource(const MixLayer& layer, const Context& context, MixPlan& plan, const std::string& levelName);
    MixPlan Start(const MixImage& mix, const RetroGame* game, const RetroSystem*& system, Context& context);

    const GenericData::GDDocument& m_document;
    ScrapedSlotResolver m_resolver;
};

} // namespace RetroManager
