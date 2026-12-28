#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "Export/ExportAction.h"
#include "Export/ExportBiosCount.h"
#include "Export/ExportGameListWork.h"
#include "Export/ExportManifest.h"
#include "Export/ExportMode.h"
#include "Export/ExportProblem.h"
#include "Export/ExportRunPlanItem.h"
#include "Import/ImportSourceInfo.h"

namespace RetroManager
{

// What an export is going to do: per file one of add, replace, keep, remove (and forget, conflict), per system what happens to its game
// list, the problems found, and the totals. Built by ExportPlanner without writing anything; ExportExecutor runs this same plan, so what
// the user is shown is what happens. Plain data: it can be kept, shown and moved between threads.
struct ExportRunPlan
{
    ExportMode mode = ExportMode::Everything;
    std::filesystem::path root;
    std::string destinationName;
    bool keepDeviceState = true;
    // The sources the files are read from (indexes in the items).
    std::vector<ImportSourceInfo> sources;
    // The manifest the plan was made from; the executor starts from it.
    ExportManifest manifest;
    // Sorted by path.
    std::vector<ExportRunPlanItem> items;
    std::vector<ExportGameListWork> gameLists;
    std::vector<ExportProblem> problems;
    // Per system with a BIOS list entry: how many of the listed files a source has (for the Output panel).
    std::vector<ExportBiosCount> biosCounts;

    std::size_t added = 0;
    std::size_t replaced = 0;
    std::size_t kept = 0;
    std::size_t removed = 0;
    std::size_t forgotten = 0;
    std::size_t conflicts = 0;
    // Includes the estimate of every composed picture that is to be written (see composedToCopy).
    std::uint64_t bytesToCopy = 0;
    // How many of the files to add or replace are mix pictures composed by the export, and the part of bytesToCopy that is an estimate for them.
    std::size_t composedToCopy = 0;
    std::uint64_t bytesEstimated = 0;
    std::uint64_t bytesToRemove = 0;
    double seconds = 0.0;

    // Nothing to write or delete: a second export with no change.
    [[nodiscard]] bool IsEmpty() const;
    [[nodiscard]] std::size_t FilesToCopy() const { return added + replaced; }
    [[nodiscard]] std::size_t GameListsToWrite() const;
    // A few lines for a summary: "add 12 files (3.2 GB), replace 1, remove 4, keep 2,310, 2 game lists to write"; a size that includes the estimate
    // of a composed picture reads "(about 3.2 GB)".
    [[nodiscard]] std::string SummaryText() const;
    // True when a problem makes the run a failure (see ExportProblem::isFailure).
    [[nodiscard]] bool HasFailureProblem() const;
    // How many media files to add or replace are published from the scrape (files of the scrape cache, and files used where they are).
    [[nodiscard]] std::size_t PublishedToCopy() const;
    // A size for a text: "3.2 GB", or "about 3.2 GB" when `estimated` (the size includes the estimate of composed pictures).
    [[nodiscard]] static std::string SizeText(std::uint64_t bytes, bool estimated);
};

} // namespace RetroManager
