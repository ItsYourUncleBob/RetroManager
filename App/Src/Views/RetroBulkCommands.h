#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "Curation/BulkCommandKind.h"
#include "Curation/BulkRequest.h"
#include "Curation/BulkResult.h"
#include "Signals.h"

namespace GenericData
{
class GDEEditorApplication;
class GDEMenuModel;
class GDECommandRegistry;
} // namespace GenericData

namespace RetroManager
{

class RetroServiceCommands;

// The bulk curation commands (BulkPlanner, BulkApplier): Include All, Exclude All, Exclude Low Rated, Order Alphabetically, Order By
// Ranking, Clear / Copy Favorites and Clear / Copy Kid Games. They are in the "Curation" submenu of the "Collection" menu, and the first
// five also in the project tree's context menu of a system.
//
// Where they act is the tree selection, and every one of them needs one (nothing is done to "everything" by accident): the games of the
// selected systems, the selected games themselves (the property commands only; the ordering commands take the systems of the selected
// games), and the systems below a selected container such as "Systems". All are disabled while a job runs, no project is open or nothing
// that they work on is selected.
//
// Each is one undo step. A plan of at most DefaultSynchronousLimit steps is applied at once (about 0.03 s at most); a bigger one runs as a
// job under the modal progress dialog. A one-line summary per system and a total go to the log; the total also to the status bar.
class RetroBulkCommands : public GenericData::SignalReceiver
{
public:
    // The most steps (changed games, plus the games of reordered systems) applied without a progress dialog. A step costs the editor about
    // 5 microseconds (the system's games showing in the project tree, Hide Excluded on or off: Docs/Design/Curation.md, "Measurements"), so
    // 5,000 steps stay near 0.03 s, far below the first draw of the progress dialog.
    static constexpr std::size_t DefaultSynchronousLimit = 5000;
    // The most per-system lines written to the log; the rest is counted.
    static constexpr std::size_t MaxLogLines = 40;
    static constexpr std::string_view MenuTitle = "C&uration";

    static constexpr std::array<BulkCommandKind, 9> Kinds = {BulkCommandKind::IncludeAll,         BulkCommandKind::ExcludeAll,    BulkCommandKind::ExcludeLowRated,
                                                              BulkCommandKind::OrderAlphabetically, BulkCommandKind::OrderByRanking, BulkCommandKind::ClearFavorites,
                                                              BulkCommandKind::CopyFavorites,       BulkCommandKind::ClearKidGames,  BulkCommandKind::CopyKidGames};

    // Registers the commands and the project tree's context entries.
    RetroBulkCommands(GenericData::GDEEditorApplication& editor, RetroServiceCommands& services);
    ~RetroBulkCommands() override;
    RetroBulkCommands(const RetroBulkCommands&) = delete;
    RetroBulkCommands& operator=(const RetroBulkCommands&) = delete;

    // The "Curation" submenu, added to the Collection menu.
    void BuildMenu(GenericData::GDEMenuModel& model) const;

    // Runs the command on the selection (nothing when CanRun is false).
    void Run(BulkCommandKind kind);
    [[nodiscard]] bool CanRun(BulkCommandKind kind) const;
    // The request for the present selection (no systems and no games when nothing fitting is selected).
    [[nodiscard]] BulkRequest RequestFor(BulkCommandKind kind) const;
    // Plans bigger than this run as a job (tests make it small).
    void SetSynchronousLimit(std::size_t steps) { m_synchronousLimit = steps; }
    // The result of the last command that finished (also one that did nothing).
    const BulkResult& LastResult() const { return m_last; }

    // The command slots, one pair per command (a command's slot has no arguments).
    void IncludeAll() { Run(BulkCommandKind::IncludeAll); }
    void ExcludeAll() { Run(BulkCommandKind::ExcludeAll); }
    void ExcludeLowRated() { Run(BulkCommandKind::ExcludeLowRated); }
    void OrderAlphabetically() { Run(BulkCommandKind::OrderAlphabetically); }
    void OrderByRanking() { Run(BulkCommandKind::OrderByRanking); }
    void ClearFavorites() { Run(BulkCommandKind::ClearFavorites); }
    void CopyFavorites() { Run(BulkCommandKind::CopyFavorites); }
    void ClearKidGames() { Run(BulkCommandKind::ClearKidGames); }
    void CopyKidGames() { Run(BulkCommandKind::CopyKidGames); }
    bool CanIncludeAll() const { return CanRun(BulkCommandKind::IncludeAll); }
    bool CanExcludeAll() const { return CanRun(BulkCommandKind::ExcludeAll); }
    bool CanExcludeLowRated() const { return CanRun(BulkCommandKind::ExcludeLowRated); }
    bool CanOrderAlphabetically() const { return CanRun(BulkCommandKind::OrderAlphabetically); }
    bool CanOrderByRanking() const { return CanRun(BulkCommandKind::OrderByRanking); }
    bool CanClearFavorites() const { return CanRun(BulkCommandKind::ClearFavorites); }
    bool CanCopyFavorites() const { return CanRun(BulkCommandKind::CopyFavorites); }
    bool CanClearKidGames() const { return CanRun(BulkCommandKind::ClearKidGames); }
    bool CanCopyKidGames() const { return CanRun(BulkCommandKind::CopyKidGames); }

private:
    void Register(GenericData::GDECommandRegistry& commands, BulkCommandKind kind, void (RetroBulkCommands::*run)(), bool (RetroBulkCommands::*can)() const);
    void OnBulkFinished(const BulkResult& result);
    void Report(const BulkResult& result);

    GenericData::GDEEditorApplication& m_editor;
    RetroServiceCommands& m_services;
    BulkResult m_last;
    std::size_t m_synchronousLimit = DefaultSynchronousLimit;
};

} // namespace RetroManager
