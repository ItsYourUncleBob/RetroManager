#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace RetroManager
{

// One thing a directory export will create: a folder or a file, with its share path and its path below the export folder (parts joined
// with "/").
struct ExportPlanItem
{
    std::string sharePath;
    std::string relativePath;
    bool isDirectory = false;
    std::uint64_t size = 0;
};

// The result of walking a directory before copying: what will be written (parents before children) and what is left out, with the
// reason.
struct ExportPlan
{
    std::vector<ExportPlanItem> items;
    std::vector<std::string> skipped;
    // Listing a folder failed; the walk went on without it.
    std::vector<std::string> failures;
    std::uint64_t totalBytes = 0;
    std::size_t fileCount = 0;
    bool cancelled = false;
};

} // namespace RetroManager
