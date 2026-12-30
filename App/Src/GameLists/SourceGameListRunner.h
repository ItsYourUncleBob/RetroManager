#pragma once

#include <cstddef>
#include <string>

#include "GameLists/SourceGameListReport.h"
#include "GameLists/SourceGameListSnapshot.h"

namespace RetroManager
{

// Writes the game lists of a SourceGameListSnapshot one system per Step, so that a progress dialog stays alive and can cancel. The project is
// not touched (the snapshot is a plain value). A cancel ends the run after the system being written; the systems not yet reached are listed
// in the report as cancelled.
class SourceGameListRunner
{
public:
    enum class State
    {
        Running,
        Done,
        Cancelled
    };

    explicit SourceGameListRunner(SourceGameListSnapshot snapshot);

    // Writes the next system. Returns the state; Running means call again.
    State Step();
    // Steps until the state is not Running.
    State RunAll();
    // Asks to stop before the next system.
    void Cancel() { m_cancelRequested = true; }

    [[nodiscard]] State GetState() const { return m_state; }
    // "Writing snes in <source>" for the progress dialog.
    [[nodiscard]] std::string Label() const;
    // 0 to 1.
    [[nodiscard]] double Progress() const;
    [[nodiscard]] const SourceGameListReport& Report() const { return m_report; }

private:
    void Finish(State state);

    SourceGameListSnapshot m_snapshot;
    SourceGameListReport m_report;
    std::size_t m_source = 0;
    std::size_t m_system = 0;
    std::size_t m_done = 0;
    std::size_t m_total = 0;
    State m_state = State::Running;
    bool m_cancelRequested = false;
};

} // namespace RetroManager
