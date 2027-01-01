#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Hashing/ChecksumWritten.h"
#include "Import/ImportProblem.h"

namespace RetroManager
{

// What Write Missing Checksums did.
struct ChecksumResult
{
    std::string sourceName;
    bool cancelled = false;
    // The lists that were written.
    std::vector<ChecksumWritten> written;
    std::vector<ImportProblem> problems;

    [[nodiscard]] std::string SummaryText() const;
};

} // namespace RetroManager
