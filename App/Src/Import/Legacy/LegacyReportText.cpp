#include "Import/Legacy/LegacyReportText.h"

#include <format>

namespace RetroManager
{

namespace
{

std::string Plural(std::size_t count, const char* one, const char* many)
{
    return std::format("{} {}", count, count == 1 ? one : many);
}

} // namespace

std::string LegacyReportText::Summary(const LegacyReport& report)
{
    const std::size_t systems = report.Counts("BatoceraSystem").converted;
    const std::size_t games = report.Counts("BatoceraGame").converted;
    const std::size_t scraperGames = report.Counts("RetroScraperGame").converted;
    const std::size_t media = report.Counts("RetroScraperGameMedia").converted + report.Counts("RetroScraperSystemMedia").converted;
    std::size_t skipped = 0;
    for (const auto& [kind, counts] : report.Kinds())
        skipped += counts.skipped;
    std::string text = std::format("{}, {}, {}, {}", Plural(systems, "system", "systems"), Plural(games, "game", "games"),
                                   Plural(scraperGames, "scraper game", "scraper games"), Plural(media, "media record", "media records"));
    text += skipped == 0 ? ", nothing skipped" : std::format(", {} skipped", skipped);
    return text;
}

std::vector<std::string> LegacyReportText::Format(const LegacyReport& report)
{
    std::vector<std::string> lines;
    lines.push_back("Import Legacy Project: done, " + Summary(report));
    for (const auto& [kind, counts] : report.Kinds())
    {
        if (counts.read == 0 && counts.converted == 0 && counts.skipped == 0)
            continue;
        std::string line = counts.read > 0 ? std::format("  {}: read {}, converted {}", kind, counts.read, counts.converted)
                                           : std::format("  {}: converted {}", kind, counts.converted);
        if (counts.skipped > 0)
            line += std::format(", skipped {}", counts.skipped);
        lines.push_back(std::move(line));
    }
    for (const LegacyReport::Problem& problem : report.Problems())
    {
        std::string line = std::format("  skipped: {}: {} ({})", problem.kind, problem.reason, problem.count);
        if (!problem.examples.empty())
        {
            line += ", first: ";
            for (std::size_t i = 0; i < problem.examples.size(); ++i)
                line += (i == 0 ? "" : "; ") + problem.examples[i];
        }
        lines.push_back(std::move(line));
    }
    for (const auto& [name, count] : report.UnknownClasses())
        lines.push_back(std::format("  skipped: class {} is not known to this version ({})", name, count));
    for (const auto& [name, count] : report.UnknownProperties())
        lines.push_back(std::format("  skipped: property {} is not known to this version ({})", name, count));
    for (const std::string& note : report.Notes())
        lines.push_back("  note: " + note);
    return lines;
}

} // namespace RetroManager
