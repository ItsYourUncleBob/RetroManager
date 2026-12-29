#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#include "Application/GDEThumbnailCache.h"
#include "Dialogs/GDEFileDialog.h"
#include "GDFileOpener.h"
#include "Menus/GDEMenuProvider.h"
#include "Scraper/Media/MediaAvailability.h"
#include "Signals.h"
#include "UniqueId.h"
#include "Views/RetroMediaCellModel.h"
#include "Widgets/GDEWidget.h"

namespace GenericData
{
class GDDocument;
class GDEEditorApplication;
class GDEButton;
class GDEGridView;
class GDELabel;
class GDEMessageDialog;
class GDESlider;
enum class GDEDialogResult;
} // namespace GenericData

namespace RetroManager
{

class RetroAddLocalMediaDialog;
class RetroAlternativesDialog;
class RetroMixEditorPanel;
class RetroScrapeCommands;

// The "Media" panel: the images of the selected game as a grid of cells, one per slot of the scraper configuration (then the mix sources, then the
// nodes no slot owns), or the system media slots of the selected system. Each cell shows the thumbnail (or "No Image" and "Missing" in the warning
// colour, with the slot's priority), the label ("Box", or "Box > Clear Logo" when a fallback filled it), the source and region, the pixel size, a mark
// when there are alternatives (asked for the cells that are painted only, from the caches: no network) and a lock mark.
//
// - What it shows: a RetroGame, or a scraped node of one (ScraperGame, ScraperGameMedia), shows that game; a RetroSystem or a node of its scraped
//   system shows the system's media; anything else leaves the panel as it is (like the Games panel); no project, or nothing selected yet, shows an
//   explanation instead of the grid.
// - It stays current without polling: it listens to the editor's selection, to the command stack (a scrape applied, a selection, a lock, undo,
//   redo, an edit of the configuration), to the documents and to RetroScrapeCommands::CacheChanged (a run ended).
// - Selecting a cell selects its scraped node in the editor (the property panel shows it) without the panel switching to another target.
// - The context menu, Return and a double click: View Alternatives..., Use Local Image..., Use Local Image and Make Preferred..., Lock, Unlock, Scrape
//   Game. "Add Local Media..." is the Add Local Media dialog of stage 7 step 5 and goes next to Use Local Image. Files dropped on a cell use the first
//   image file as that slot's local image. Every change is one undo step; a failure goes to the Output panel, the status bar and a message dialog.
// - The thumbnail size is the slider of the header; it is remembered in the user settings ("mediaCellWidth" of the RetroManager section).
class RetroMediaPanel : public GenericData::GDEWidget, public GenericData::GDEMenuProvider
{
public:
    static constexpr std::string_view PanelId = "RetroMedia";
    static constexpr std::string_view PanelKind = "RetroMedia";
    static constexpr std::string_view CellWidthKey = "mediaCellWidth";
    static constexpr int MinCellWidth = 96;
    static constexpr int MaxCellWidth = 320;
    static constexpr int DefaultCellWidth = 160;

    // The tags of the context menu.
    static constexpr int TagViewAlternatives = 1;
    static constexpr int TagUseLocal = 2;
    static constexpr int TagUseLocalPreferred = 3;
    static constexpr int TagLock = 4;
    static constexpr int TagUnlock = 5;
    static constexpr int TagScrapeGame = 6;
    // "Add Local Media...": after the two Use Local Image entries.
    static constexpr int TagAddLocalMedia = 7;
    // The context menu of a mix cell.
    static constexpr int TagEditMix = 8;
    // A cell that has a file: hands it to the system (the program registered for its type, or the file manager).
    static constexpr int TagOpen = 9;
    static constexpr int TagShowInFolder = 10;

    RetroMediaPanel(GenericData::GDEEditorApplication& editor, RetroScrapeCommands& scrape);
    ~RetroMediaPanel() override;
    RetroMediaPanel(const RetroMediaPanel&) = delete;
    RetroMediaPanel& operator=(const RetroMediaPanel&) = delete;

    // --- what it shows ---
    enum class Mode
    {
        None,
        Game,
        System
    };
    [[nodiscard]] Mode CurrentMode() const { return m_mode; }
    [[nodiscard]] const GenericData::UniqueId& TargetId() const { return m_targetId; }
    RetroMediaCellModel& Model() { return m_model; }
    const RetroMediaCellModel& Model() const { return m_model; }
    [[nodiscard]] GenericData::GDEGridView* Grid() const { return m_grid; }
    [[nodiscard]] GenericData::GDELabel* HeaderLabel() const { return m_header; }
    [[nodiscard]] GenericData::GDELabel* EmptyLabel() const { return m_empty; }
    [[nodiscard]] GenericData::GDESlider* SizeSlider() const { return m_slider; }
    MediaAvailability& Availability() { return m_availability; }
    // The panel's own thumbnail cache (decodes on the workers).
    GenericData::GDEThumbnailCache& Thumbnails() { return m_thumbnails; }

    // The Mix tab, for the mix cells' "Edit Mix" (may be null: the entry is then disabled).
    void SetMixEditor(RetroMixEditorPanel* editor);
    // What starts a program for "Open in Default Program" and "Show in Folder" (it must outlive the panel). Null (the default): both are disabled, so that nothing here ever starts a program
    // unless the application gave it the means to; tests give it a GDFakeFileOpener.
    void SetFileOpener(GenericData::GDFileOpener* opener) { m_opener = opener; }
    [[nodiscard]] GenericData::GDFileOpener* FileOpener() const { return m_opener; }
    // Reads the project again and rebuilds the cells; the selected cell stays selected when it is still there.
    void Refresh();
    // The Media cache and the other things the marks read are read again (after a run, a selection or a local image).
    void InvalidateCache();
    // The thumbnail width (clamped to the slider's range); remembered in the settings.
    void SetCellWidth(int width);

    // --- actions on a cell (an item of the grid) ---
    // The mix cell (kind Mix): opens the Mix tab for its mix with this game as the preview game; false when the cell is not a mix cell or there is no Mix tab.
    bool EditMix(int item);
    [[nodiscard]] bool CanEditMix(int item) const;
    // Opens the Alternatives dialog for the cell; false when the cell has none to offer (a system image no slot owns), a dialog is open or no project is open.
    bool ViewAlternatives(int item);
    // Asks for a file (the platform's open dialog, images first), then uses it. The dialog is `FileDialog()`.
    void UseLocalImage(int item, bool makePreferred);
    // Uses the file for the cell: one undo step. False (with the error shown) when it cannot be used.
    bool UseLocalImageFile(int item, const std::filesystem::path& file, bool makePreferred);
    // "Open in Default Program": the file of the cell goes to the system's program for its type (a video player, a PDF reader ...); nothing is played in the application. "Show in Folder":
    // the file manager shows the file. False (an error shown) when the system could not do it; false without a message when the cell has no file or there is no opener.
    bool OpenInDefaultProgram(int item);
    bool ShowInFolder(int item);
    [[nodiscard]] bool CanOpenFile(int item) const;
    // Lock or unlock the cell's own node: one undo step; false when there is nothing to change.
    bool SetLocked(int item, bool locked);
    // The Scrape Game command for the game of the panel.
    void ScrapeGame();
    // Whether the context menu entries are enabled for the cell.
    [[nodiscard]] bool CanViewAlternatives(int item) const;
    [[nodiscard]] bool CanUseLocalImage(int item) const;
    [[nodiscard]] bool CanLock(int item) const;
    [[nodiscard]] bool CanUnlock(int item) const;
    [[nodiscard]] bool CanScrapeGame() const;
    // "Add Local Media...": a game or system is shown that has a media type with no node yet, nothing runs and no dialog is open.
    [[nodiscard]] bool CanAddLocalMedia() const;
    // Opens the Add Local Media dialog for the game or system shown; false when it may not.
    bool AddLocalMedia();
    [[nodiscard]] GenericData::GDEButton* AddLocalMediaButton() const { return m_addLocalButton; }
    [[nodiscard]] RetroAddLocalMediaDialog* AddLocalMediaDialog() const { return m_addDialog; }

    [[nodiscard]] RetroAlternativesDialog* AlternativesDialog() const { return m_alternatives; }
    [[nodiscard]] GenericData::GDEFileDialog* FileDialog() const { return m_fileDialog.get(); }
    [[nodiscard]] GenericData::GDEMessageDialog* MessageDialog() const { return m_message; }
    // The text of the last error shown ("" when none).
    [[nodiscard]] const std::string& LastError() const { return m_lastError; }

    // The files of an operating system drop: the first image file of them becomes the local image of the cell under the pointer. Not handled
    // (nothing happens) outside the cells.
    bool OnFilesDropped(const GenericData::GDEFileDropEvent& event) override;
    void OnPaintOverlay(GenericData::GDEPaintContext& context) override;

    // The context menu of a cell (what BuildMenu makes for the cell the menu was opened on).
    void BuildMenuFor(int item, GenericData::GDEMenuModel& model);
    void BuildMenu(std::string_view menuName, GenericData::GDEMenuModel& model) override;
    void ExecuteCustomItem(std::string_view menuName, int tag) override;

private:
    // The target of a selection: the game or system it names, or none.
    struct Target
    {
        Mode mode = Mode::None;
        GenericData::UniqueId id;
    };

    [[nodiscard]] Target TargetForSelection() const;
    void SetTarget(Target target);
    void OnEditorSelectionChanged();
    void OnGridSelectionChanged();
    void OnItemActivated(int item);
    [[nodiscard]] bool IsMixCell(int item) const;
    void OnContextMenuRequested(int item, GenericData::GDEPoint globalPosition);
    void OnStackChanged();
    void OnDocumentOpened(GenericData::GDDocument& document);
    void OnDocumentClosing(GenericData::GDDocument& document);
    void OnCacheChanged();
    void OnSizeChanged(double value);
    void OnSizeReleased();
    void OnAlternativesClosed(GenericData::GDEDialogResult result);
    void OnAddLocalClicked() { (void)AddLocalMedia(); }
    void OnAddLocalClosed(GenericData::GDEDialogResult result);
    void UpdateAddButton();
    void OnFileChosen(const std::vector<std::filesystem::path>& files);
    void OnFileCancelled();
    void OnMessageClosed(GenericData::GDEDialogResult result);
    void ShowEmpty(const std::string& text);
    void ShowError(const std::string& command, const std::string& text);
    void SelectItemNode(int item);
    [[nodiscard]] bool CanChange() const;
    [[nodiscard]] bool IsImageFile(const std::string& path) const;

    GenericData::GDEEditorApplication& m_editor;
    RetroScrapeCommands& m_scrape;
    GenericData::GDFileOpener* m_opener = nullptr;
    RetroMixEditorPanel* m_mixEditor = nullptr;
    GenericData::GDEThumbnailCache m_thumbnails;
    MediaAvailability m_availability;
    RetroMediaCellModel m_model;
    GenericData::GDELabel* m_header = nullptr;
    GenericData::GDELabel* m_sizeLabel = nullptr;
    GenericData::GDESlider* m_slider = nullptr;
    GenericData::GDEButton* m_addLocalButton = nullptr;
    RetroAddLocalMediaDialog* m_addDialog = nullptr;
    GenericData::Connection m_addDialogClosed;
    GenericData::GDEGridView* m_grid = nullptr;
    GenericData::GDELabel* m_empty = nullptr;
    Mode m_mode = Mode::None;
    GenericData::UniqueId m_targetId;
    // The cell that is selected, to select it again after a refresh.
    GenericData::UniqueId m_keptSlotId;
    GenericData::UniqueId m_keptNodeId;
    // The cell of the open context menu / file dialog (ids, as the project can change before the answer).
    int m_menuItem = -1;
    GenericData::UniqueId m_askSlotId;
    GenericData::UniqueId m_askNodeId;
    bool m_askPreferred = false;
    bool m_pushing = false;
    bool m_syncing = false;
    RetroAlternativesDialog* m_alternatives = nullptr;
    GenericData::Connection m_alternativesClosed;
    std::unique_ptr<GenericData::GDEFileDialog> m_fileDialog;
    GenericData::GDEMessageDialog* m_message = nullptr;
    GenericData::Connection m_messageClosed;
    std::string m_lastError;
};

} // namespace RetroManager
