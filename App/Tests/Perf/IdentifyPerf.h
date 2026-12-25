#pragma once

namespace RetroManagerPerf
{

// The identification phases of RetroManagerSourcesPerf (Docs/Design/Identification.md).
//
// IdentifyPhase: `games` generated games with hashes in `systems` systems, identified against generated made-up DAT files (`files` files
// of both forms holding about `entries` entries in all, a fifth of the games not in any of them): wall time and the times of the phases, the
// longest main-thread stall, the peak memory, undo, redo and a repeat run. Prints "name: value unit" lines; returns the exit code.
int IdentifyPhase(int games, int systems, int files, int entries);

// DatXmlPhase: a generated MAME-style XML DAT of about `megabytes` MB read either into the library's XML document (`dom` true) or with the
// streaming reader; time and peak memory. Run each in a process of its own.
int DatXmlPhase(int megabytes, bool dom);

} // namespace RetroManagerPerf
