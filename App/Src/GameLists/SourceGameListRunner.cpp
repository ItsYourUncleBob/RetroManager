#include "GameLists/SourceGameListRunner.h"

#include <format>

#include "GameLists/SourceGameListWriter.h"

namespace RetroManager
{

SourceGameListRunner::SourceGameListRunner(SourceGameListSnapshot snapshot) : m_snapshot(std::move(snapshot)), m_total(m_snapshot.SystemCount())
{
    if (m_total == 0)
        m_state = State::Done;
}

SourceGameListRunner::State SourceGameListRunner::Step()
{
    if (m_state != State::Running)
        return m_state;
    if (m_cancelRequested)
    {
        Finish(State::Cancelled);
        return m_state;
    }
    while (m_source < m_snapshot.sources.size() && m_system >= m_snapshot.sources[m_source].systems.size())
    {
        ++m_source;
        m_system = 0;
    }
    if (m_source >= m_snapshot.sources.size())
    {
        Finish(State::Done);
        return m_state;
    }
    const SourceGameListSource& source = m_snapshot.sources[m_source];
    m_report.systems.push_back(SourceGameListWriter::Write(source, source.systems[m_system]));
    ++m_system;
    ++m_done;
    if (m_done >= m_total)
        Finish(State::Done);
    return m_state;
}

SourceGameListRunner::State SourceGameListRunner::RunAll()
{
    while (Step() == State::Running)
    {
    }
    return m_state;
}

void SourceGameListRunner::Finish(State state)
{
    m_state = state;
    if (state != State::Cancelled)
        return;
    m_report.cancelled = true;
    // The rest is listed, not written.
    for (std::size_t s = m_source; s < m_snapshot.sources.size(); ++s)
    {
        const SourceGameListSource& source = m_snapshot.sources[s];
        for (std::size_t i = (s == m_source ? m_system : 0); i < source.systems.size(); ++i)
        {
            SourceGameListSystemResult result;
            result.sourceName = source.name;
            result.systemFolder = source.systems[i].folderName;
            result.outcome = SourceGameListOutcome::Cancelled;
            m_report.systems.push_back(std::move(result));
        }
    }
}

std::string SourceGameListRunner::Label() const
{
    if (m_state != State::Running || m_source >= m_snapshot.sources.size() || m_system >= m_snapshot.sources[m_source].systems.size())
        return "Write Gamelist To Source";
    return std::format("Writing {} in {}", m_snapshot.sources[m_source].systems[m_system].folderName, m_snapshot.sources[m_source].name);
}

double SourceGameListRunner::Progress() const
{
    return m_total == 0 ? 1.0 : static_cast<double>(m_done) / static_cast<double>(m_total);
}

} // namespace RetroManager
