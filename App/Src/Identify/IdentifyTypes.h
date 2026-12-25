#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Import/ImportProblem.h"
#include "UniqueId.h"

namespace RetroManager
{

// What to identify. Where the DAT files are comes from the project (Games Config: DatPaths and LibretroDatabasePath).
struct IdentifyRequest
{
    // The RetroSystem items; empty means every system of the project.
    std::vector<GenericData::UniqueId> systems;
};

// What identifying did to one system.
struct IdentifySystemSummary
{
    // The system's folder name.
    std::string system;
    // Games looked at (all the games of the system).
    std::size_t games = 0;
    // Known now: found in a DAT file (those that were before and still are included).
    std::size_t known = 0;
    // Games with hashes (an arcade game has its file name) that no DAT file lists.
    std::size_t unknown = 0;
    // Games without hashes: not checked (compute hashes first).
    std::size_t withoutHashes = 0;
    // Games whose name was replaced by the DAT's name now.
    std::size_t renamed = 0;
};

// What Identify Games did.
struct IdentifyResult
{
    bool cancelled = false;
    bool failed = false;
    std::string error;

    // DAT files found, read, unreadable, and not DAT files at all (skipped).
    std::size_t filesFound = 0;
    std::size_t filesRead = 0;
    std::size_t filesUnreadable = 0;
    std::size_t filesNotDat = 0;
    // Entries seen in the DAT files, and entries (or rest of a file) skipped because they were damaged.
    std::size_t entriesSeen = 0;
    std::size_t malformedEntries = 0;

    std::size_t gamesLooked = 0;
    std::size_t known = 0;
    std::size_t unknown = 0;
    std::size_t withoutHashes = 0;
    // Names replaced; names left alone because the user typed them or a scrape set them; games that now share a name with another game
    // of their system.
    std::size_t renamed = 0;
    std::size_t namesKept = 0;
    std::size_t duplicateNames = 0;
    // Games changed (one or more of the identification properties or the name), and changes not applied because the project changed meanwhile.
    std::size_t gamesChanged = 0;
    std::size_t skipped = 0;
    std::vector<IdentifySystemSummary> systems;
    std::vector<std::string> notes;
    std::vector<ImportProblem> problems;

    double readSeconds = 0.0;
    double planSeconds = 0.0;
    double applySeconds = 0.0;

    // The text for the output log: the counts in a sentence, a line per system, then the problems.
    [[nodiscard]] std::string SummaryText() const;
    // True when the project was changed.
    [[nodiscard]] bool ChangedProject() const { return gamesChanged != 0; }
};

} // namespace RetroManager
