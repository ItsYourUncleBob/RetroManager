#pragma once

#include "Export/ExportProblem.h"
#include "Export/ExportSystemSnapshot.h"

namespace RetroManager
{

class RetroSystem;
class ScrapedSlotResolver;

// What the games of a system publish: for every game, the slots of the scraper configuration (ScraperGameMediaConfig) that have an output tag
// and a file, as the Media tab shows them (the slot's own node, or a fallback). Main thread only (the resolver reads the model and the disk);
// it fills ExportGameSnapshot::mediaName and ::published, and adds the problems it finds:
//   - two configurations (media slots, and the output tags of mix configurations, which publish into the same tags) with one output tag for
//     the system: DuplicateDestination, the first in configuration order publishes (media slots come before mix configurations);
//   - an output tag that cannot be a folder name, or a media name that cannot be used: InvalidPath;
//   - two games of the system with one media name: DuplicateDestination, the first one publishes;
//   - a slot whose node records a file that is not on disk: MissingInSource (the slot counts as empty), ten per system and a count after them.
// Mix sources and system media are not published.
class ExportPublishList
{
public:
    ExportPublishList() = delete;

    // `system` is the model's system that `snapshot` was made from (its included games are the snapshot's games, in order).
    static void Fill(const RetroSystem& system, ExportSystemSnapshot& snapshot, ScrapedSlotResolver& resolver, std::vector<ExportProblem>& problems);
};

} // namespace RetroManager
