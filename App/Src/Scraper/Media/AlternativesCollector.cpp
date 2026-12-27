#include "Scraper/Media/AlternativesCollector.h"

#include <algorithm>

#include "Data/Scraper/ScraperGameMedia.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Media/MediaTypeNames.h"

namespace RetroManager
{

namespace
{

struct Context
{
    const MediaCacheStore& cache;
    const ResolvedSlots& resolved;
    MediaFileCheck& files;
    std::int32_t platform = 0;
};

std::filesystem::path FileOfRecord(const ResolvedSlots& resolved, const MediaRecord& record)
{
    return ScrapeCachePaths::ResolveStorageLocation(resolved.cacheRoot, resolved.systemId, record.storageLocation.text);
}

std::string LabelOf(const MediaRecord& record)
{
    const std::string type = record.isSystemMedia ? MediaTypeNames::Display(record.SystemMediaType()) : MediaTypeNames::Display(record.MediaType());
    return type + " - " + MediaTypeNames::SourceAndRegion(record.Source(), record.region.text);
}

// Adds the record when it has a file; false when it was left out.
bool Offer(const Context& context, const MediaRecord& record, std::vector<AlternativeEntry>& out)
{
    if (record.isPeekedOnly || record.storageLocation.text.empty())
        return false;
    const std::filesystem::path file = FileOfRecord(context.resolved, record);
    if (!context.files.Exists(file))
        return false;
    AlternativeEntry entry;
    entry.record = record;
    entry.file = file;
    entry.label = LabelOf(record);
    out.push_back(std::move(entry));
    return true;
}

// Marks the current one (by storage location), puts it first when it was not among the entries, and lists a picture once.
void Finish(const Context& context, const std::string& currentLocation, std::int32_t pinType, bool system, std::vector<AlternativeEntry>& entries,
            std::vector<AlternativeEntry>& out)
{
    std::vector<AlternativeEntry> ordered;
    const auto isCurrent = [&](const AlternativeEntry& entry) { return !currentLocation.empty() && entry.record.storageLocation.text == currentLocation; };
    const bool present = std::any_of(entries.begin(), entries.end(), isCurrent);
    if (!currentLocation.empty() && !present)
    {
        // The record with the current file's location, whoever it is filed under.
        for (const auto& [id, record] : context.cache.Records())
        {
            if (record.platform != context.platform || record.isSystemMedia != system || record.storageLocation.text != currentLocation)
                continue;
            if (Offer(context, record, ordered))
                break;
        }
    }
    for (AlternativeEntry& entry : entries)
        ordered.push_back(std::move(entry));

    for (AlternativeEntry& entry : ordered)
    {
        entry.isCurrent = isCurrent(entry);
        entry.isPreferred = system ? entry.record.IsPreferredForSystem(pinType) : entry.record.IsPreferredFor(pinType);
        // Current picture wins over an equal one (so that the mark is not lost).
        const auto twin = std::find_if(out.begin(), out.end(), [&](const AlternativeEntry& kept) { return AlternativesCollector::SamePicture(kept.record, entry.record); });
        if (twin == out.end())
            out.push_back(std::move(entry));
        else if (entry.isCurrent && !twin->isCurrent)
            *twin = std::move(entry);
        else if (entry.isPreferred && !twin->isPreferred)
            twin->isPreferred = true;
    }
}

} // namespace

bool AlternativesCollector::SamePicture(const MediaRecord& a, const MediaRecord& b)
{
    return (!a.sourceUrl.text.empty() && a.sourceUrl.text == b.sourceUrl.text) || (!a.crc.text.empty() && a.crc.text == b.crc.text);
}

std::vector<AlternativeEntry> AlternativesCollector::ForGameSlot(const MediaCacheStore& cache, const RetroSystemTable& table, const ResolvedSlots& resolved,
                                                                 const ResolvedSlot& slot, MediaFileCheck* files)
{
    std::vector<AlternativeEntry> out;
    const RetroSystemInfo* info = table.Find(resolved.systemId);
    if (info == nullptr || slot.isSystemSlot)
        return out;
    MediaFileCheck own(false);
    Context context{cache, resolved, files != nullptr ? *files : own, info->cacheId};
    std::vector<AlternativeEntry> entries;
    for (const GameImageMediaType type : slot.gameTypes)
        for (const MediaRecord* record : cache.RecordsForGameAndType(context.platform, resolved.cacheName, static_cast<std::int32_t>(type)))
            if (!record->isSystemMedia)
                Offer(context, *record, entries);
    const std::string current = slot.gameNode != nullptr ? slot.gameNode->StorageLocation() : std::string();
    Finish(context, current, static_cast<std::int32_t>(slot.gameTypes.empty() ? GameImageMediaType::BoxFront : slot.gameTypes.front()), false, entries, out);
    for (AlternativeEntry& entry : out)
        entry.filedElsewhere = entry.record.gameName.text != resolved.cacheName ||
                               std::find(slot.gameTypes.begin(), slot.gameTypes.end(), entry.record.MediaType()) == slot.gameTypes.end();
    return out;
}

std::vector<AlternativeEntry> AlternativesCollector::ForSystemSlot(const MediaCacheStore& cache, const RetroSystemTable& table, const ResolvedSlots& resolved,
                                                                   const ResolvedSlot& slot, MediaFileCheck* files)
{
    std::vector<AlternativeEntry> out;
    const RetroSystemInfo* info = table.Find(resolved.systemId);
    if (info == nullptr || !slot.isSystemSlot)
        return out;
    MediaFileCheck own(false);
    Context context{cache, resolved, files != nullptr ? *files : own, info->cacheId};
    std::vector<AlternativeEntry> entries;
    for (const SystemImageMediaType type : slot.systemTypes)
        for (const MediaRecord* record : cache.RecordsForSystemAndType(context.platform, static_cast<std::int32_t>(type)))
            Offer(context, *record, entries);
    const std::string current = slot.systemNode != nullptr ? slot.storageLocation : std::string();
    Finish(context, current, static_cast<std::int32_t>(slot.systemTypes.empty() ? SystemImageMediaType::SystemLogo : slot.systemTypes.front()), true, entries, out);
    return out;
}

std::vector<AlternativeEntry> AlternativesCollector::ForGameNode(const MediaCacheStore& cache, const RetroSystemTable& table, const ResolvedSlots& resolved,
                                                                 const ResolvedOrphan& orphan, MediaFileCheck* files)
{
    std::vector<AlternativeEntry> out;
    const RetroSystemInfo* info = table.Find(resolved.systemId);
    if (info == nullptr || orphan.gameNode == nullptr)
        return out;
    MediaFileCheck own(false);
    Context context{cache, resolved, files != nullptr ? *files : own, info->cacheId};
    std::vector<AlternativeEntry> entries;
    const GameImageMediaType type = orphan.gameNode->MediaType();
    for (const MediaRecord* record : cache.RecordsForGameAndType(context.platform, resolved.cacheName, static_cast<std::int32_t>(type)))
        if (!record->isSystemMedia)
            Offer(context, *record, entries);
    Finish(context, orphan.gameNode->StorageLocation(), static_cast<std::int32_t>(type), false, entries, out);
    for (AlternativeEntry& entry : out)
        entry.filedElsewhere = entry.record.gameName.text != resolved.cacheName || entry.record.MediaType() != type;
    return out;
}

} // namespace RetroManager
