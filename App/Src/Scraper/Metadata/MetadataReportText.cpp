#include "Scraper/Metadata/MetadataReportText.h"

#include <format>

namespace RetroManager
{

std::string MetadataReportText::Summary(const MetadataReport& report)
{
    std::string text = std::format("Scrape Metadata: {} games changed, {} fields filled (ScreenScraper {}, LaunchBox {}); {} games nothing was found for", report.gamesChanged,
                                   report.fieldsFilled, report.perSource[0], report.perSource[1], report.gamesNotFound);
    if (report.cancelled)
        text += "; cancelled";
    return text;
}

std::string MetadataReportText::Format(const MetadataReport& report)
{
    std::string text = Summary(report) + "\n";
    text += std::format("  Games: {} in scope, {} looked at, {} with text from a source, {} nothing found, {} all fields the user's, {} not looked at\n", report.gamesInScope,
                        report.gamesLookedAt, report.gamesFound, report.gamesNotFound, report.gamesAllUser, report.gamesSkipped);
    text += std::format("  Changed: {} games ({} found but already the same, {} no longer in the project)\n", report.gamesChanged, report.gamesUnchanged, report.gamesGone);
    for (const MetadataField field : MetadataFields::All())
    {
        const std::size_t index = MetadataFields::Index(field);
        if (report.perField[index] != 0)
            text += std::format("  {}: {} (ScreenScraper {}, LaunchBox {})\n", MetadataFields::PropertyName(field), report.perField[index],
                                report.perSourceAndField[0][index], report.perSourceAndField[1][index]);
    }
    text += std::format("  ScreenScraper: {} requests, {} stored answers read, {} games it does not know, {} games it failed for\n", report.requests, report.storedAnswersRead,
                        report.screenScraperNotFound, report.failedGames);
    for (const auto& [failure, count] : report.failures)
        text += std::format("  failed: {} game{}: {}\n", count, count == 1 ? "" : "s", failure);
    if (report.stoppedEarly)
        text += "  ScreenScraper stopped being used during the run: " + report.stopReason + "\n";
    if (!report.notFound.empty())
    {
        text += std::format("  Nothing found for {} games, the first {}:\n", report.gamesNotFound, report.notFound.size());
        for (const std::string& game : report.notFound)
            text += "    " + game + "\n";
    }
    for (const std::string& note : report.notes)
        text += "  " + note + "\n";
    text += std::format("  {:.1f} s\n", report.seconds);
    return text;
}

} // namespace RetroManager
