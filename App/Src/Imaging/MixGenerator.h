#pragma once

#include <expected>
#include <map>
#include <string>

#include "Error.h"
#include "GDDocument.h"
#include "Imaging/MixCompositor.h"
#include "Imaging/MixGenerateTypes.h"
#include "Imaging/MixIndex.h"
#include "Imaging/MixPlanBuilder.h"

namespace RetroManager
{

class MixImage;
class RetroGame;
class ScraperGame;
class ScraperGameMixConfig;

// The indexes of the generated pictures a main-thread caller has read, by system id (so that asking about the pictures of one system's games does
// not read the file again each time). Drop it (or Clear) after a run.
class MixIndexCache
{
public:
    void Clear() { m_indexes.clear(); }
    [[nodiscard]] const MixIndex& Of(const std::filesystem::path& projectFolder, const std::string& systemId);

private:
    std::map<std::string, MixIndex> m_indexes;
};

// The state of one generated picture, for the UI.
struct MixGeneratedStatus
{
    MixOutput output;
    // Empty when the output can exist; else why not ("the output tag is empty", "the game has no ROM path", ...).
    std::string problem;
    bool fileExists = false;
    // The mix has a complete layout for the game now.
    bool hasActiveLevel = false;
    // The file exists, a layout is complete, and the tag stored for the file is the tag now.
    bool current = false;
    std::string tag;
    std::string storedTag;
    // When no layout is complete: what is missing.
    std::string whyNoLevel;
};

// The generated pictures of mixes (main-thread side): which outputs a project has, the snapshot of a run, the state of one picture, and a
// picture made now for a preview. Generating never changes the project: no property is written, there is no undo step and the document is not
// made dirty (the hidden ProcessedImageTags property of ScraperGame stays unused). Run it with MixGenerateRun.
//
// Which outputs: every scraped game (a ScraperGame, whether or not the game is included, as the old tool did) with every ScraperGameMixConfig of the
// scraper configuration that covers the game's system (ScrapeSlotCatalog), when its OutputTag is not empty and it refers to a Mix. An output that
// cannot exist (an unusable tag or file name, a game without a ROM path, two outputs for one file) is listed as one that cannot be built.
class MixGenerator
{
public:
    MixGenerator() = delete;

    // The snapshot of a run; the Error is for a project that was never saved (the Generated folder is beside the project file).
    [[nodiscard]] static std::expected<MixGenerateSnapshot, GenericData::Error> BuildSnapshot(MixPlanBuilder& builder, const MixGenerateScope& scope,
                                                                                              MixGenerateMode mode);

    // The state of the picture of one mix configuration for one scraped game (cheap: one plan, one tag, one file check).
    [[nodiscard]] static MixGeneratedStatus Query(MixPlanBuilder& builder, const ScraperGameMixConfig& config, const ScraperGame& game,
                                                  MixIndexCache* indexes = nullptr);

    // The picture of the mix of a configuration for a game, composed now (a preview; nothing is written).
    [[nodiscard]] static std::expected<MixComposeResult, GenericData::Error> ComposeNow(MixPlanBuilder& builder, const ScraperGameMixConfig& config,
                                                                                         const ScraperGame& game, const MixComposeOptions& options = {});
};

} // namespace RetroManager
