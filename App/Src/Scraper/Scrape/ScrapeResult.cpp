#include "Scraper/Scrape/ScrapeResult.h"

namespace RetroManager
{

const char* ScrapeOutcomeName(ScrapeOutcome outcome)
{
    switch (outcome)
    {
    case ScrapeOutcome::Downloaded: return "Downloaded";
    case ScrapeOutcome::FromCache: return "FromCache";
    case ScrapeOutcome::Seeded: return "Seeded";
    case ScrapeOutcome::StaticFile: return "StaticFile";
    case ScrapeOutcome::SystemMedia: return "SystemMedia";
    case ScrapeOutcome::SystemImage: return "SystemImage";
    case ScrapeOutcome::NotFound: return "NotFound";
    case ScrapeOutcome::Failed: return "Failed";
    case ScrapeOutcome::Skipped: return "Skipped";
    case ScrapeOutcome::Unchanged: return "Unchanged";
    case ScrapeOutcome::Kept: return "Kept";
    case ScrapeOutcome::Cleared: return "Cleared";
    case ScrapeOutcome::Pixelcade: return "Pixelcade";
    }
    return "Unknown";
}

} // namespace RetroManager
