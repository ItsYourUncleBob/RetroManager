#include "Scraper/Media/MediaMaintenanceText.h"

#include <format>

namespace RetroManager
{

namespace
{

const char* Plural(std::size_t count, const char* one, const char* many)
{
    return count == 1 ? one : many;
}

} // namespace

std::string MediaMaintenanceText::Count(std::size_t value)
{
    std::string digits = std::to_string(value);
    std::string text;
    for (std::size_t i = 0; i < digits.size(); ++i)
    {
        if (i != 0 && (digits.size() - i) % 3 == 0)
            text += ',';
        text += digits[i];
    }
    return text;
}

ReevaluateSummary MediaMaintenanceText::Summarize(const ScrapeRunResult& run, const ScrapeSnapshot& snapshot)
{
    ReevaluateSummary summary;
    summary.looked = snapshot.SlotCount();
    summary.locked = snapshot.slotsLocked;
    for (const ScrapeSlotResult& slot : run.slots)
    {
        switch (slot.outcome)
        {
        case ScrapeOutcome::Unchanged:
            ++summary.stayed;
            if (slot.failure.find("pinned") != std::string::npos)
                ++summary.pinned;
            break;
        case ScrapeOutcome::Skipped:
            ++summary.skipped;
            break;
        case ScrapeOutcome::Failed:
            ++summary.failed;
            break;
        case ScrapeOutcome::NotFound:
            ++summary.stayed;
            break;
        default:
            ++summary.changed;
            break;
        }
    }
    return summary;
}

std::string MediaMaintenanceText::ReevaluateStatus(std::string_view command, const ReevaluateSummary& summary, bool cancelled)
{
    std::string text = std::format("{}: {} {} looked at: {} changed, {} stayed", command, summary.looked, Plural(summary.looked, "slot", "slots"), summary.changed,
                                   summary.stayed);
    if (summary.pinned != 0)
        text += std::format(" ({} pinned)", summary.pinned);
    text += std::format(", {} skipped", summary.skipped);
    if (summary.failed != 0)
        text += std::format(", {} failed", summary.failed);
    if (summary.locked != 0)
        text += std::format("; {} locked {} not touched", summary.locked, Plural(summary.locked, "slot was", "slots were"));
    if (cancelled)
        text += ", cancelled";
    return text;
}

std::string MediaMaintenanceText::Reevaluate(std::string_view command, const ScrapeRunResult& run, const ReevaluateSummary& summary,
                                             const ScrapeApplyReport* applied)
{
    std::string text = ReevaluateStatus(command, summary, run.cancelled) + std::format("; {:.1f} s", run.seconds);
    std::size_t failures = 0;
    for (const ScrapeSlotResult& slot : run.slots)
        if (slot.outcome == ScrapeOutcome::Failed && failures++ < 50)
            text += std::format("\n  failed: {} / {}: {}", slot.gameName, slot.slotName, slot.failure);
    for (const std::string& note : run.notes)
        text += "\n  note: " + note;
    if (applied != nullptr)
    {
        if (applied->changed)
            text += std::format("\n  the project received {} new {} (one undo step)", applied->gameMediaCreated + applied->systemMediaCreated,
                                Plural(applied->gameMediaCreated + applied->systemMediaCreated, "image", "images"));
        else
            text += "\n  the project was not changed";
        for (const std::string& note : applied->notes)
            text += "\n  note: " + note;
    }
    return text;
}

std::string MediaMaintenanceText::VerifyQuestion(std::size_t records)
{
    return std::format(
        "The media cache has {} {}.\n\nVerify Media Cache removes the records whose file is missing from MediaCache.dat. No file is deleted, and the project is "
        "not changed (it may then point at images that are gone; the report lists them). Records that were peeked only, or that refer to a file of yours "
        "outside the cache, stay.\n\nContinue?",
        Count(records), Plural(records, "record", "records"));
}

std::string MediaMaintenanceText::VerifyStatus(std::string_view command, const VerifyResult& result)
{
    if (result.cancelled)
        return std::format("{}: cancelled; nothing was removed", command);
    const std::size_t kept = result.checked - result.removed;
    return std::format("{}: {} {} checked, {} removed, {} kept", command, Count(result.checked), Plural(result.checked, "record", "records"), Count(result.removed),
                       Count(kept));
}

std::string MediaMaintenanceText::Verify(std::string_view command, const VerifyResult& result, const std::vector<MissingNode>& dangling)
{
    std::string text = VerifyStatus(command, result) + std::format("; {:.1f} s", result.seconds);
    if (result.cancelled)
        return text;
    for (const auto& [system, counts] : result.systems)
        if (counts.removed != 0)
            text += std::format("\n  removed: {}: {} of {} {}", system.empty() ? std::string("(other)") : system, Count(counts.removed), Count(counts.checked),
                                Plural(counts.checked, "record", "records"));
    if (result.keptPeeked != 0)
        text += std::format("\n  kept: {} peeked-only {} (known to exist, no file by design)", Count(result.keptPeeked), Plural(result.keptPeeked, "record", "records"));
    if (result.keptInPlaceMissing != 0)
        text += std::format("\n  kept: {} {} of your own files whose file is missing now (it may be on a drive that is not connected)",
                            Count(result.keptInPlaceMissing), Plural(result.keptInPlaceMissing, "record", "records"));
    if (result.keptUnknownPlatform != 0)
        text += std::format("\n  kept: {} {} of a platform the system table does not know", Count(result.keptUnknownPlatform),
                            Plural(result.keptUnknownPlatform, "record", "records"));
    if (dangling.empty())
        text += "\n  the project points at no missing file";
    else
    {
        text += std::format("\n  skipped: the project has {} {} that point at a file that is missing (no node was changed):", Count(dangling.size()),
                            Plural(dangling.size(), "node", "nodes"));
        std::size_t listed = 0;
        for (const MissingNode& node : dangling)
        {
            if (listed++ >= MaxListedNodes)
                break;
            text += std::format("\n    {}{}{}: {}", node.systemId, node.systemId.empty() ? "" : " / ", node.gameName, node.storageLocation);
        }
        if (dangling.size() > MaxListedNodes)
            text += std::format("\n    ... and {} more", Count(dangling.size() - MaxListedNodes));
    }
    return text;
}

} // namespace RetroManager
