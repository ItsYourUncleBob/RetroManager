#pragma once

namespace RetroManagerPerf
{

// The import phase of RetroManagerSourcesPerf: `games` generated games in `systems` systems, imported twice (first and repeat), undone and
// saved, with memory lines (working set, private bytes, heap in use) after each phase. `heapInRun` also walks the heaps at the phase changes inside
// the first import: that shows the memory per phase but its time is part of the first import's times. Prints "name: value unit" lines. Returns the
// process exit code.
int ImportPhase(int games, int systems, bool heapInRun);

} // namespace RetroManagerPerf
