#pragma once

namespace RetroManagerPerf
{

// The import phase of RetroManagerSourcesPerf: `games` generated games in `systems` systems, imported twice (first and repeat), undone and
// saved. Prints "name: value unit" lines. Returns the process exit code.
int ImportPhase(int games, int systems);

} // namespace RetroManagerPerf
