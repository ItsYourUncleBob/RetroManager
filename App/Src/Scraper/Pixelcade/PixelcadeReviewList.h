#pragma once

#include <expected>
#include <string>
#include <vector>

#include "Error.h"
#include "GDDocument.h"
#include "Scraper/Pixelcade/PixelcadeIndex.h"
#include "Scraper/Pixelcade/PixelcadeReviewEntry.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// What "Review Pixelcade Matches" shows.
struct PixelcadeReviewReport
{
    // The folder as it is now (a folder that is not set or not there lists nothing; `stateText` says why).
    PixelcadeIndex::State state = PixelcadeIndex::State::NotSet;
    std::string stateText;
    // The questionable matches, in system, game and slot order.
    std::vector<PixelcadeReviewEntry> entries;
    // Slots looked at (games with a Pixelcade level in their chain and no locked node), and how they came out.
    std::size_t slotsLooked = 0;
    std::size_t confident = 0;
    std::size_t questionable = 0;
    std::size_t noMatch = 0;
    // Slots left out because their node is Locked.
    std::size_t locked = 0;
    // Seconds the scan of the folder and the matching took.
    double seconds = 0.0;
};

// The questionable Pixelcade matches of a project, a system or some games, found WITHOUT scraping: the folder is read once and every game whose
// configuration has a PixelcadeOnly level in a slot's chain is matched against it (the matcher of the scrape). A slot whose node is Locked is not listed
// (the person decided, or accepted a match before); neither is a slot whose node already uses the candidate file. Main thread, reads the model, changes
// nothing. Scope: Project and System take the effectively included games, Games takes exactly the given ones (as ScrapeSnapshotBuilder does).
class PixelcadeReviewList
{
public:
    PixelcadeReviewList() = delete;

    [[nodiscard]] static std::expected<PixelcadeReviewReport, GenericData::Error> Build(const GenericData::GDDocument& document, const RetroSystemTable& table,
                                                                                       const ScrapeScopeRequest& request);
};

} // namespace RetroManager
