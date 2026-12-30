#include "Scraper/Media/AlternativeSlotCheck.h"

#include <string>
#include <vector>

#include "Scraper/LaunchBox/LaunchBoxNameKey.h"
#include "Scraper/LaunchBox/LaunchBoxRequest.h"
#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Scraper/Media/AlternativeCandidates.h"
#include "Scraper/Scrape/ScrapeSourceOrder.h"
#include "Scraper/ScreenScraper/ScreenScraperSystemMap.h"

namespace RetroManager
{

namespace
{

bool Asks(ImageSource source, MediaSource wanted)
{
    for (const MediaSource asked : ScrapeSourceOrder::ForDimensionSearch(source))
        if (asked == wanted)
            return true;
    return false;
}

} // namespace

AlternativeAvailability AlternativeSlotCheck::Evaluate(const AlternativeSlotQuery& query, AlternativeSourceReader& reader)
{
    AlternativeAvailability availability;
    AlternativeCandidates candidates(query.currentUrl, query.currentCrc);

    // What the Alternatives dialog lists: the cache's pictures, then what its search adds from ScreenScraper's answer and LaunchBox's index (each only
    // for a type whose source setting asks that source).
    std::vector<AlternativeRecord> records;
    for (const AlternativeSlotQuery::TypeSource& type : query.types)
    {
        records.clear();
        reader.CacheRecords(query, type.type, records);
        for (const AlternativeRecord& record : records)
            // The record of the shown picture is the current one (by its storage location, as the dialog marks it), whatever its URL and CRC say.
            if (record.usable && (query.currentLocation.empty() || record.location != query.currentLocation) && candidates.Add(record.url, record.crc))
                availability.cache = true;
    }

    std::vector<std::string> crcs;
    for (const AlternativeSlotQuery::TypeSource& type : query.types)
    {
        if (!Asks(type.source, MediaSource::ScreenScraper))
            continue;
        for (const std::string_view wanted : ScreenScraperSystemMap::TypeStringsForGameMedia(type.type))
        {
            crcs.clear();
            reader.ScreenScraperCrcs(query, wanted, crcs);
            for (const std::string& crc : crcs)
                if (candidates.Add({}, crc))
                    availability.screenScraper = true;
        }
    }

    std::vector<AlternativeOffer> offers;
    for (const AlternativeSlotQuery::TypeSource& type : query.types)
    {
        if (!Asks(type.source, MediaSource::LaunchBox))
            continue;
        offers.clear();
        reader.LaunchBoxImages(query, type.type, offers);
        for (const AlternativeOffer& offer : offers)
            if (candidates.Add(offer.url, offer.crc))
                availability.launchBox = true;
    }

    availability.any = candidates.Any();
    return availability;
}

void AlternativeSlotCheck::LaunchBoxOffers(const LaunchBoxResolver* launchBox, const AlternativeSlotQuery& query, GameImageMediaType type, std::vector<AlternativeOffer>& out)
{
    if (launchBox == nullptr || query.launchBoxNames == nullptr)
        return;
    LaunchBoxRequest request;
    request.platformNames = *query.launchBoxNames;
    request.isArcade = query.isArcade;
    request.gameName = query.gameName;
    request.romBaseName = LaunchBoxNameKey::RomBaseName(query.romPath);
    request.mediaType = type;
    for (const LaunchBoxCandidate& found : launchBox->ResolveAll(request))
        out.push_back({found.url, found.crc});
}

} // namespace RetroManager
