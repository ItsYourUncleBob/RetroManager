#include "Hashing/ChecksumResult.h"

#include <format>

namespace RetroManager
{

std::string ChecksumResult::SummaryText() const
{
    std::size_t entries = 0;
    for (const ChecksumWritten& list : written)
        entries += list.entries;
    std::string text = std::format("Write Missing Checksums ({}): filled {} entries in {} list(s)", sourceName, entries, written.size());
    if (cancelled)
        text += "; cancelled, the lists already written stay";
    if (!problems.empty())
        text += std::format("; {} problem(s)", problems.size());
    for (const ChecksumWritten& list : written)
        text += std::format("\n  {}: {} entries filled, backup {}", list.folderName, list.entries, list.backupName);
    for (const ImportProblem& problem : problems)
        text += "\n  problem: " + problem.Text();
    return text;
}

} // namespace RetroManager
