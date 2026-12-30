#include "GameLists/SourceGameListReport.h"

namespace RetroManager
{

std::size_t SourceGameListReport::WrittenSystems() const
{
    std::size_t count = 0;
    for (const SourceGameListSystemResult& result : systems)
        count += result.outcome == SourceGameListOutcome::Written ? 1 : 0;
    return count;
}

std::size_t SourceGameListReport::SkippedSystems() const
{
    std::size_t count = 0;
    for (const SourceGameListSystemResult& result : systems)
        count += result.outcome == SourceGameListOutcome::Skipped ? 1 : 0;
    return count;
}

std::size_t SourceGameListReport::GamesWritten() const
{
    std::size_t count = 0;
    for (const SourceGameListSystemResult& result : systems)
        count += result.gamesWritten;
    return count;
}

} // namespace RetroManager
