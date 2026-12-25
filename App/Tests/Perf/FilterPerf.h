#pragma once

namespace RetroManagerPerf
{

// The Filter By List File phase of RetroManagerSourcesPerf (Docs/Design/Curation.md): `games` generated games in `systems` systems (made-up titles),
// each system filtered in turn by a generated list of `lines` lines (about two thirds of them name a game of the system, a tenth carry an
// alias, the rest name nothing). Prints the plan time, apply time, wall time and longest main-thread stall of the slowest and the average run,
// the undo and redo time of one filter, and a repeat run that must plan nothing. Title scores only (no LaunchBox data). Returns the exit code.
int FilterPhase(int games, int systems, int lines);

} // namespace RetroManagerPerf
