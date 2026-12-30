#include "GameLists/SourceGameListReportText.h"

#include <format>

#include "GameLists/SourceGameListWriter.h"
#include "Path.h"

namespace RetroManager
{

namespace
{

const char* Plural(std::size_t count, const char* one, const char* many)
{
    return count == 1 ? one : many;
}

} // namespace

std::string SourceGameListReportText::Question(const SourceGameListSnapshot& snapshot)
{
    const std::size_t systems = snapshot.SystemCount();
    const std::size_t games = snapshot.GameCount();
    std::string text = std::format("Write Gamelist To Source will write a gamelist.xml for {} {} ({} {}) into the folders of the source{}:\n\n", systems,
                                   Plural(systems, "system", "systems"), games, Plural(games, "game", "games"), snapshot.sources.size() == 1 ? "" : "s");
    for (const SourceGameListSource& source : snapshot.sources)
    {
        if (source.systems.empty())
            continue;
        text += std::format("{} ({} {}):\n", source.name, source.systems.size(), Plural(source.systems.size(), "system", "systems"));
        std::size_t shown = 0;
        for (const SourceGameListSystem& system : source.systems)
        {
            if (++shown > 8)
            {
                text += std::format("  and {} more\n", source.systems.size() - 8);
                break;
            }
            text += std::format("  {}: {}\n", GenericData::Path::ToUtf8(SourceGameListWriter::SystemFolder(source.location, system.folderName)),
                                system.games.size());
        }
    }
    text += "\nA gamelist.xml that is already there is replaced; the first one is copied to gamelist.xml.bak, unless a gamelist.xml.bak is there already. "
            "The project is not changed.\n\nContinue?";
    return text;
}

std::vector<std::string> SourceGameListReportText::Format(const SourceGameListReport& report)
{
    std::vector<std::string> lines;
    lines.push_back(std::format("Write Gamelist To Source: {} written ({} {}), {} skipped{}", report.WrittenSystems(), report.GamesWritten(),
                                Plural(report.GamesWritten(), "game", "games"), report.SkippedSystems(), report.cancelled ? ", cancelled" : ""));
    for (const SourceGameListSystemResult& result : report.systems)
    {
        const std::string who = result.sourceName + " / " + result.systemFolder;
        if (result.outcome == SourceGameListOutcome::Cancelled)
        {
            lines.push_back(std::format("  skipped: {}: cancelled before it was reached", who));
            continue;
        }
        std::string backup;
        switch (result.backup)
        {
        case SourceGameListBackup::NoOriginal: backup = "no gamelist.xml was there"; break;
        case SourceGameListBackup::Made: backup = "backup made (gamelist.xml.bak)"; break;
        case SourceGameListBackup::Kept: backup = "backup kept (gamelist.xml.bak was there already)"; break;
        }
        std::string extra;
        if (result.gamesWithoutRom > 0)
            extra += std::format("; {} without a ROM in the folder left out", result.gamesWithoutRom);
        if (result.mediaMissing > 0)
            extra += std::format("; {} media tags without a file left out", result.mediaMissing);
        if (result.gamesExcluded > 0)
            extra += std::format("; {} excluded from the project not written", result.gamesExcluded);
        if (result.outcome == SourceGameListOutcome::Written)
            lines.push_back(std::format("  {}: {} {} written to {}; {}{}", who, result.gamesWritten, Plural(result.gamesWritten, "game", "games"),
                                        result.folder, backup, extra));
        else
            lines.push_back(std::format("  skipped: {}: {}{}{}", who, result.reason,
                                        result.backup == SourceGameListBackup::Made ? " (gamelist.xml.bak was made)" : "", extra));
    }
    return lines;
}

std::string SourceGameListReportText::Summary(const SourceGameListReport& report)
{
    return std::format("Write Gamelist To Source: {} {} written, {} skipped{}", report.WrittenSystems(), Plural(report.WrittenSystems(), "system", "systems"),
                       report.SkippedSystems(), report.cancelled ? ", cancelled" : "");
}

} // namespace RetroManager
