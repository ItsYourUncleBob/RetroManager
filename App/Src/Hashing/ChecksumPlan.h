#pragma once

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "Hashing/ChecksumSystem.h"
#include "Import/ImportProblem.h"
#include "Import/ImportSourceInfo.h"

namespace RetroManager
{

// What Write Missing Checksums would do to a source. Made by SourceChecksumLook; nothing has been written.
struct ChecksumPlan
{
    ImportSourceInfo source;
    // The systems that have a list that could be read, sorted by folder name.
    std::vector<ChecksumSystem> systems;
    std::vector<ImportProblem> problems;
    bool cancelled = false;
    // Why the source could not be looked at, else empty.
    std::string error;
    // True when there is something to fill and no list that needs it can be written.
    bool notWritable = false;

    // The entries that would be filled, the lists they are in, and the entries left out by reason.
    [[nodiscard]] std::size_t ToFill() const;
    [[nodiscard]] std::size_t ListsToWrite() const;
    [[nodiscard]] std::map<std::string, std::size_t> LeftOut() const;
};

} // namespace RetroManager
