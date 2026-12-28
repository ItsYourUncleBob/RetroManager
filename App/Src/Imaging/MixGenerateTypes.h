#pragma once

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "Imaging/MixPlan.h"
#include "UniqueId.h"

namespace RetroManager
{

// Which pictures a run regenerates.
enum class MixGenerateMode
{
    // The tag stored for the picture differs from the tag now, or the file is missing.
    Stale,
    // Only a picture whose file is missing.
    Missing,
    // Every picture.
    All
};

// What a run covers: the whole project, some systems (RetroSystem ids), or some games (RetroGame ids; the id of a ScraperGame is taken too).
struct MixGenerateScope
{
    enum class Kind
    {
        Project,
        Systems,
        Games
    };

    Kind kind = Kind::Project;
    std::vector<GenericData::UniqueId> ids;

    [[nodiscard]] static MixGenerateScope Project() { return {}; }
    [[nodiscard]] static MixGenerateScope Systems(std::vector<GenericData::UniqueId> systems) { return {Kind::Systems, std::move(systems)}; }
    [[nodiscard]] static MixGenerateScope Games(std::vector<GenericData::UniqueId> games) { return {Kind::Games, std::move(games)}; }
};

// One output of one game: the picture of a ScraperGameMixConfig with an output tag for a game that was scraped.
struct MixOutput
{
    GenericData::UniqueId gameId;
    GenericData::UniqueId mixConfigId;
    std::string systemId;
    std::string gameName;
    std::string romStem;
    std::string outputTag;
    // "<output tag>/<rom stem>", the key of the index.
    std::string key;
    // Absolute.
    std::filesystem::path file;
};

// What a run does with an output, decided on the main thread when the snapshot is made.
enum class MixGenerateAction
{
    // Compose and write the picture.
    Generate,
    // The picture is current (or, in Missing mode, there): nothing to do.
    UpToDate,
    // No layout of the mix is complete for this game: the old picture is removed (a stale picture must not be exported).
    Remove,
    // Nothing can be made and there is nothing to remove: `reason` says why.
    CannotBuild
};

// One output with its plan, plain data (a copy of the plan, no pointer into the model).
struct MixGenerateItem
{
    MixOutput output;
    MixPlan plan;
    MixGenerateAction action = MixGenerateAction::CannotBuild;
    // The tag now (empty without an active level), and the tag the index holds.
    std::string tag;
    std::string storedTag;
    bool fileExists = false;
    // Why: for Remove and CannotBuild, the reason; for Generate, what made it stale ("tag changed", "file missing", "regenerate all").
    std::string reason;
};

// Everything a run needs, made on the main thread by MixGenerateSnapshotBuilder.
struct MixGenerateSnapshot
{
    std::filesystem::path projectFolder;
    MixGenerateMode mode = MixGenerateMode::Stale;
    std::vector<MixGenerateItem> items;
    // Problems found while making the snapshot (a damaged index file, ...).
    std::vector<std::string> notes;
};

// One line of the report.
struct MixGenerateEntry
{
    std::string systemId;
    std::string gameName;
    std::string outputTag;
    std::filesystem::path file;
    // "generated", "removed: Marquee Mix has no complete layout ...", "failed: ...".
    std::string text;
};

// What a run did.
struct MixGenerateReport
{
    std::vector<MixGenerateEntry> generated;
    // Pictures that were current (or, in Missing mode, there): counted, not listed.
    std::size_t upToDate = 0;
    // Old pictures removed because no layout is complete for the game now; the text says why.
    std::vector<MixGenerateEntry> removed;
    // Nothing could be built and nothing was there.
    std::vector<MixGenerateEntry> cannotBuild;
    // A picture that could not be composed or written; the text is the error.
    std::vector<MixGenerateEntry> failed;
    // Outputs that were not looked at because the run was cancelled.
    std::size_t notProcessed = 0;
    bool cancelled = false;
    // Problems with the index files and the snapshot's notes.
    std::vector<std::string> notes;

    [[nodiscard]] std::size_t Total() const { return generated.size() + upToDate + removed.size() + cannotBuild.size() + failed.size() + notProcessed; }
    // "Generated 12 pictures, 40 up to date, 2 removed, 1 cannot be built, 1 failed" and then the details, one line each.
    [[nodiscard]] std::string Text() const;
    // One line for the status bar: "Mix images: 120 generated, 30 up to date, 4 removed, 2 cannot be built" (", 1 failed" and ", cancelled" when they apply).
    [[nodiscard]] std::string StatusLine() const;
};

// Counters of a running run, for a progress display; any thread may read.
struct MixGenerateProgress
{
    std::atomic<std::size_t> total{0};
    std::atomic<std::size_t> done{0};
    std::atomic<std::size_t> generated{0};
    std::atomic<std::size_t> failed{0};
};

} // namespace RetroManager
