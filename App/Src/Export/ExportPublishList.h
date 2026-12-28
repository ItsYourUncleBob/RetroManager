#pragma once

#include "Export/ExportProblem.h"
#include "Export/ExportSystemSnapshot.h"

namespace RetroManager
{

class MixPlanBuilder;
class RetroSystem;
class ScrapedSlotResolver;

// What the games of a system publish: for every game, the slots of the scraper configuration (ScraperGameMediaConfig) that have an output tag
// and a file, as the Media tab shows them (the slot's own node, or a fallback), and the mixes (ScraperGameMixConfig) that have an output tag and
// a complete layout for the game, as the Media tab's mix cells show them (the plan of the scraped game, or of the game alone when it was never
// scraped). A mix is published as a Composed picture that carries its plan (a copy of the active level) and its MixTag; the export composes it
// at the copy. Main thread only (the resolver and the plan builder read the model and the disk); it fills ExportGameSnapshot::mediaName and
// ::published, and adds the problems it finds:
//   - two configurations (media slots, and the output tags of mix configurations, which publish into the same tags) with one output tag for
//     the system: DuplicateDestination, the first in configuration order publishes (media slots come before mix configurations; the mix that
//     loses publishes nothing);
//   - a mix configuration without a Mix, or whose output tag cannot be a folder name: nothing is published for it (InvalidPath for the tag);
//   - games that have no complete layout of a mix: one Note per system and mix ("N game(s) have no complete layout for <mix>"); nothing is
//     published for them (the source's medium for the tag stays);
//   - an output tag that cannot be a folder name, or a media name that cannot be used: InvalidPath;
//   - two games of the system with one media name: DuplicateDestination, the first one publishes;
//   - a slot whose node records a file that is not on disk: MissingInSource (the slot counts as empty), ten per system and a count after them.
// Mix sources and system media are not published.
class ExportPublishList
{
public:
    ExportPublishList() = delete;

    // `system` is the model's system that `snapshot` was made from (its included games are the snapshot's games, in order). `plans` makes the
    // mix plans; it may share the file check of `resolver`.
    static void Fill(const RetroSystem& system, ExportSystemSnapshot& snapshot, ScrapedSlotResolver& resolver, MixPlanBuilder& plans, std::vector<ExportProblem>& problems);
};

} // namespace RetroManager
