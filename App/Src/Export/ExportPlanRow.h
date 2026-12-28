#pragma once

#include <cstdint>
#include <string>

#include "Export/ExportPlanRowAction.h"

namespace RetroManager
{

// One row of the table of the plan dialog: a file the export adds, replaces or removes, a file in the way, a game list to write, a problem
// or a note.
struct ExportPlanRow
{
    ExportPlanRowAction action = ExportPlanRowAction::Note;
    // "ROM", "media", "mix picture" (composed by the export), "BIOS", "game list", ...; for a problem or note what kind it is ("not in a source", "note").
    std::string kind;
    // The system's id; empty when the row is not about one.
    std::string system;
    // The game's name; empty for a system's own files.
    std::string game;
    // Relative to the destination's root; may be empty (a note).
    std::string path;
    // Bytes, for the rows about a file.
    std::uint64_t size = 0;
    bool hasSize = false;
    // The size is an estimate (a mix picture that the export composes: the real size is known when it has been written); shown as "about 1.3 MB".
    bool sizeEstimated = false;
    // How many files the row stands for (more than one only for a row that gives the total of additions).
    std::size_t count = 1;
    // Of those files, how many are mix pictures composed by the export.
    std::size_t composed = 0;
    // Why, or what the problem is.
    std::string detail;
};

} // namespace RetroManager
