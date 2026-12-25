#pragma once

namespace RetroManagerPerf
{

// The bulk curation phase of RetroManagerSourcesPerf (Docs/Design/Curation.md): `games` generated games in `systems` systems (made-up titles,
// ratings and rankings spread evenly), every bulk command run on all systems at once. For each command: plan time, apply time (one call),
// the longest slice of a 100 ms sliced apply (the main-thread stall under the progress dialog), undo, redo, the plan of a repeat run (must be
// empty) and the peak working set of the process so far. Returns the exit code.
int BulkPhase(int games, int systems);

} // namespace RetroManagerPerf
