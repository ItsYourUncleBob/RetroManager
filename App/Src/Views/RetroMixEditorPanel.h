#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Dialogs/GDEDialog.h"
#include "Imaging/MixCanvasItems.h"
#include "Imaging/MixComposeResult.h"
#include "Imaging/MixEdit.h"
#include "Imaging/MixPlan.h"
#include "Imaging/MixPreviewGames.h"
#include "Signals.h"
#include "UniqueId.h"
#include "Views/RetroDeferredCall.h"
#include "Views/RetroMixComposeRun.h"
#include "Widgets/GDECanvasView.h"
#include "Widgets/GDEWidget.h"

namespace GenericData
{
class GDDocument;
class GDEButton;
class GDECheckBox;
class GDEDropdown;
class GDEEditorApplication;
class GDELabel;
} // namespace GenericData

namespace RetroManager
{

class MixImage;
class RetroGamePickerDialog;
class RetroScrapeCommands;

// The "Mix" panel: the mix level that the tree selection belongs to, composited by the core for a preview game, with an outline over every layer that
// can be selected, moved, resized and rotated.
//
// - What it shows: a MixImage or MixImageFallback; the level that holds the selected MixLayer (any depth), image operation or embedded source; for a
//   ScraperGameMixConfig, its mix. Anything else selected leaves the panel as it is (the header names the mix), so games can be picked in the tree while
//   a mix is looked at. With no mix ever selected it says so.
// - The preview game: a system dropdown and a game button (a dialog with a filter: thousands of games do not fit a combo box), Previous and Next, and
//   "Follow selection": a game selected in the tree becomes the preview game. The first game is the first scraped game for which the mix has a complete
//   level, else the first scraped game.
// - The picture is the core's composite of the shown level (MixCompositor::ComposeLevel with skipMissing, so a level that is not complete for this
//   game shows what exists), made on a worker, latest request wins. It is made again when the shown level or the game changes, when anything in the
//   project changes (property edits, undo, redo, a scrape) and when a run changed the scrape cache; bursts give one recomposition per pass of the main
//   queue.
// - Dragging an outline changes the layer once, when the drag ends, in one undo step (MixEdit); Escape cancels; the arrow keys nudge by 1 (Shift: 10)
//   canvas pixels, one undo step per key press.
class RetroMixEditorPanel : public GenericData::GDEWidget
{
public:
    static constexpr std::string_view PanelId = "RetroMix";
    static constexpr std::string_view PanelKind = "RetroMix";

    RetroMixEditorPanel(GenericData::GDEEditorApplication& editor, RetroScrapeCommands& scrape);
    ~RetroMixEditorPanel() override;
    RetroMixEditorPanel(const RetroMixEditorPanel&) = delete;
    RetroMixEditorPanel& operator=(const RetroMixEditorPanel&) = delete;

    // --- what it shows ---
    [[nodiscard]] const GenericData::UniqueId& MixId() const { return m_mixId; }
    [[nodiscard]] const GenericData::UniqueId& LevelId() const { return m_levelId; }
    [[nodiscard]] const GenericData::UniqueId& LayerId() const { return m_layerId; }
    [[nodiscard]] const GenericData::UniqueId& GameId() const { return m_gameId; }
    [[nodiscard]] bool FollowsSelection() const;
    [[nodiscard]] GenericData::GDECanvasView* Canvas() const { return m_canvas; }
    [[nodiscard]] GenericData::GDELabel* HeaderLabel() const { return m_header; }
    [[nodiscard]] GenericData::GDELabel* StatusLabel() const { return m_status; }
    [[nodiscard]] GenericData::GDELabel* PlaceholderLabel() const { return m_placeholder; }
    [[nodiscard]] GenericData::GDELabel* ZoomLabel() const { return m_zoom; }
    [[nodiscard]] GenericData::GDEDropdown* LevelPicker() const { return m_levels; }
    [[nodiscard]] GenericData::GDEDropdown* SystemPicker() const { return m_systems; }
    [[nodiscard]] GenericData::GDEButton* GameButton() const { return m_gameButton; }
    [[nodiscard]] GenericData::GDEButton* PreviousButton() const { return m_previous; }
    [[nodiscard]] GenericData::GDEButton* NextButton() const { return m_next; }
    [[nodiscard]] GenericData::GDEButton* FitButton() const { return m_fit; }
    [[nodiscard]] GenericData::GDEButton* CentreButton() const { return m_centre; }
    [[nodiscard]] GenericData::GDEButton* ActualButton() const { return m_actual; }
    [[nodiscard]] GenericData::GDECheckBox* FollowCheckBox() const { return m_follow; }
    // The outlines as the last composition made them.
    [[nodiscard]] const MixCanvasItemSet& Items() const { return m_itemSet; }
    [[nodiscard]] const MixComposeResult& LastResult() const { return m_result; }
    // The plan of the shown level of the last request (levels[shownLevel] of the whole plan), and which level applies to the preview game.
    [[nodiscard]] int AppliedLevel() const { return m_appliedLevel; }
    // Results delivered so far (tests wait for it to grow).
    [[nodiscard]] std::uint64_t ComposedCount() const { return m_composedCount; }
    // A recomposition is waiting or running.
    [[nodiscard]] bool IsBusy() const { return m_defer.IsPending() || m_run.IsRunning(); }

    // --- actions ---
    // Shows the level (the mix or one of its fallbacks) by selecting it in the project tree; false when the id is not a level of the shown mix.
    bool ShowLevel(const GenericData::UniqueId& levelId);
    // Shows a mix with this game as the preview game: selects the mix in the tree and the Mix tab (Edit Mix of the Media tab). False when either is not
    // in the project.
    bool ShowMix(const GenericData::UniqueId& mixId, const GenericData::UniqueId& gameId);
    // The preview game (any RetroGame of the project; the pickers list the scraped ones).
    bool SetPreviewGame(const GenericData::UniqueId& gameId);
    // The scraped game before / after the preview game in its system; false at the ends.
    bool StepGame(bool next);
    // Opens the game picker over the scraped games of the preview system; false when there are none or it is open.
    bool ChooseGame();
    [[nodiscard]] RetroGamePickerDialog* PickerDialog() const { return m_picker; }
    void SetFollowSelection(bool follow);
    // Selects the layer in the tree (what clicking its outline does).
    bool SelectLayer(const GenericData::UniqueId& layerId);

    // Recomposes now (what the deferred call does): reads the model, builds the plan on this thread and starts the worker.
    void Recompose();
    // Asks for a recomposition after the current pass of the main queue.
    void RequestRecompose() { m_defer.Request(); }

private:
    void OnEditorSelectionChanged();
    void OnStackChanged();
    void OnCacheChanged();
    void OnDocumentOpened(GenericData::GDDocument& document);
    void OnDocumentClosing(GenericData::GDDocument& document);
    void OnDeferred();
    void OnComposed(std::uint64_t number, const MixComposeResult& result);
    void OnComposeFailed(std::uint64_t number, const std::string& text);
    void OnCanvasSelection(std::optional<std::uint64_t> id);
    void OnDragBegan(std::uint64_t id);
    void OnDragEnded(std::uint64_t id, GenericData::GDECanvasItem item, bool cancelled);
    void OnNudged(std::uint64_t id, double dx, double dy);
    void OnViewChanged();
    void OnLevelPicked(int index);
    void OnSystemPicked(int index);
    void OnFitClicked();
    void OnCentreClicked();
    void OnActualClicked();
    void OnGameClicked() { (void)ChooseGame(); }
    void OnPreviousClicked() { (void)StepGame(false); }
    void OnNextClicked() { (void)StepGame(true); }
    void OnFollowToggled(bool follow);
    void OnPickerClosed(GenericData::GDEDialogResult result);

    void ShowPlaceholder(const std::string& text);
    void ShowEditor();
    void RebuildLevelPicker(const MixImage& mix);
    void RebuildSystemPicker(GenericData::GDDocument& document);
    void PushItems();
    void UpdateStatus();
    void UpdateGameControls(GenericData::GDDocument& document);
    void ApplyEdit(std::uint64_t id, const MixEditResult& edit);
    [[nodiscard]] const MixCanvasItemSet* ItemsForEdit(std::uint64_t id) const;

    GenericData::GDEEditorApplication& m_editor;
    RetroScrapeCommands& m_scrape;
    RetroDeferredCall m_defer;
    RetroMixComposeRun m_run;

    GenericData::GDELabel* m_header = nullptr;
    GenericData::GDELabel* m_placeholder = nullptr;
    GenericData::GDELabel* m_status = nullptr;
    GenericData::GDELabel* m_zoom = nullptr;
    GenericData::GDEWidget* m_toolbar = nullptr;
    GenericData::GDEWidget* m_gameBar = nullptr;
    GenericData::GDEDropdown* m_levels = nullptr;
    GenericData::GDEDropdown* m_systems = nullptr;
    GenericData::GDEButton* m_gameButton = nullptr;
    GenericData::GDEButton* m_previous = nullptr;
    GenericData::GDEButton* m_next = nullptr;
    GenericData::GDEButton* m_fit = nullptr;
    GenericData::GDEButton* m_centre = nullptr;
    GenericData::GDEButton* m_actual = nullptr;
    GenericData::GDECheckBox* m_follow = nullptr;
    GenericData::GDECanvasView* m_canvas = nullptr;
    RetroGamePickerDialog* m_picker = nullptr;
    GenericData::Connection m_pickerClosed;

    // What is shown: ids, because the project can change under the panel.
    GenericData::UniqueId m_mixId;
    GenericData::UniqueId m_levelId;
    GenericData::UniqueId m_layerId;
    GenericData::UniqueId m_gameId;
    GenericData::UniqueId m_systemId;
    std::vector<GenericData::UniqueId> m_levelIds;
    std::vector<MixPreviewSystem> m_systemList;
    bool m_fitNext = true;
    bool m_syncing = false;
    bool m_pushing = false;

    // The last request and its result.
    MixLevelPlan m_shownPlan;
    std::vector<std::string> m_planNotes;
    std::string m_appliedText;
    std::string m_composeError;
    int m_appliedLevel = -1;
    MixComposeResult m_result;
    MixCanvasItemSet m_itemSet;
    std::uint64_t m_requested = 0;
    std::uint64_t m_composedCount = 0;

    // A drag in progress: the outline as it was when it began.
    std::uint64_t m_dragId = 0;
    GenericData::GDECanvasItem m_dragStart;
};

} // namespace RetroManager
