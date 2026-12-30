#include "Views/RetroMediaPanel.h"

#include <algorithm>
#include <cctype>
#include <format>

#include "Application/GDEApplication.h"
#include "Application/GDEEditorApplication.h"
#include "Application/GDEWindow.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDSelection.h"
#include "Imaging/MixCellBuilder.h"
#include "Imaging/MixPlanBuilder.h"
#include "Layout/GDEBoxLayout.h"
#include "Log.h"
#include "Menus/GDEMenuModel.h"
#include "Menus/GDEPopupMenu.h"
#include "Path.h"
#include "Rendering/GDEPaintContext.h"
#include "Scraper/Media/LocalMedia.h"
#include "Scraper/Media/MediaSelection.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Systems/RetroSystemTableService.h"
#include "Views/RetroAddLocalMediaDialog.h"
#include "Views/RetroAlternativesDialog.h"
#include "Views/RetroMixEditorPanel.h"
#include "Views/RetroScrapeCommands.h"
#include "Views/RetroViewSettings.h"
#include "Widgets/GDEButton.h"
#include "Views/RetroMediaGridView.h"
#include "Widgets/GDEGridView.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDESlider.h"
#include "Widgets/GDEWidgetSupport.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

// Keeps a flag raised for the lifetime of the object.
class FlagScope
{
public:
    explicit FlagScope(bool& flag) : m_flag(flag), m_before(flag) { m_flag = true; }
    ~FlagScope() { m_flag = m_before; }
    FlagScope(const FlagScope&) = delete;
    FlagScope& operator=(const FlagScope&) = delete;

private:
    bool& m_flag;
    bool m_before;
};

GDEThumbnailCacheOptions ThumbnailOptions()
{
    GDEThumbnailCacheOptions options;
    options.maxWidth = RetroMediaPanel::MaxCellWidth;
    options.maxHeight = RetroMediaPanel::MaxCellWidth;
    return options;
}

} // namespace

RetroMediaPanel::RetroMediaPanel(GDEEditorApplication& editor, RetroScrapeCommands& scrape)
    : GDEWidget("retroMediaPanel"),
      m_editor(editor),
      m_scrape(scrape),
      m_thumbnails(editor.Application().Workers(), ThumbnailOptions()),
      m_availability(RetroSystemTableService::Table()),
      m_model(m_thumbnails, m_availability)
{
    auto columnLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = columnLayout.get();
    column->SetMargins(GDEInsets{GDEWidgetSupport::Metric("viewInset"), 0.0f, GDEWidgetSupport::Metric("viewInset"), GDEWidgetSupport::Metric("viewInset")});
    column->SetSpacing(0.0f);
    SetLayout(std::move(columnLayout));

    auto* toolbar = AddChild(std::make_unique<GDEWidget>("retroMediaToolbar"));
    auto rowLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Horizontal);
    GDEBoxLayout* row = rowLayout.get();
    toolbar->SetLayout(std::move(rowLayout));
    m_header = toolbar->AddChild(std::make_unique<GDELabel>());
    m_header->SetToolTip("The game or system whose media the grid shows");
    auto* sizeCaption = toolbar->AddChild(std::make_unique<GDELabel>("Size:"));
    m_slider = toolbar->AddChild(std::make_unique<GDESlider>());
    m_slider->SetToolTip("The size of the thumbnails");
    m_slider->SetRange(MinCellWidth, MaxCellWidth, 16);
    const int width = std::clamp(RetroViewSettings::GetInt(editor, CellWidthKey, DefaultCellWidth), MinCellWidth, MaxCellWidth);
    m_slider->SetValue(width);
    m_sizeLabel = toolbar->AddChild(std::make_unique<GDELabel>(std::format("{} px", width)));
    m_addLocalButton = toolbar->AddChild(std::make_unique<GDEButton>("Add Local Media..."));
    m_addLocalButton->SetToolTip("Use a picture from your own folders for a media type this has no image of yet");
    row->AddWidget(m_header, 3.0f);
    row->AddWidget(m_addLocalButton, 0.0f);
    row->AddWidget(sizeCaption, 0.0f);
    row->AddWidget(m_slider, 1.0f);
    row->AddWidget(m_sizeLabel, 0.0f);
    column->AddWidget(toolbar, 0.0f);
    m_model.SetCellWidth(width);

    m_grid = AddChild(std::make_unique<RetroMediaGridView>());
    m_grid->SetSelectionMode(GDESelectionMode::Single);
    m_grid->SetModel(&m_model);
    column->AddWidget(m_grid, 1.0f);
    m_empty = AddChild(std::make_unique<GDELabel>());
    m_empty->SetWordWrap(true);
    m_empty->SetColorToken("@TextMuted");
    m_empty->SetTextAlignment(GDEAlignment::Center);
    column->AddWidget(m_empty, 1.0f);

    m_slider->ValueChanged.Connect(this, &RetroMediaPanel::OnSizeChanged);
    m_slider->Released.Connect(this, &RetroMediaPanel::OnSizeReleased);
    m_addLocalButton->Clicked.Connect(this, &RetroMediaPanel::OnAddLocalClicked);
    m_grid->SelectionChanged.Connect(this, &RetroMediaPanel::OnGridSelectionChanged);
    m_grid->ItemActivated.Connect(this, &RetroMediaPanel::OnItemActivated);
    m_grid->ContextMenuRequested.Connect(this, &RetroMediaPanel::OnContextMenuRequested);
    m_editor.Selection().Changed.Connect(this, &RetroMediaPanel::OnEditorSelectionChanged);
    m_editor.Stack().Changed.Connect(this, &RetroMediaPanel::OnStackChanged);
    m_editor.Documents().DocumentOpened.Connect(this, &RetroMediaPanel::OnDocumentOpened);
    m_editor.Documents().DocumentClosing.Connect(this, &RetroMediaPanel::OnDocumentClosing);
    m_scrape.CacheChanged.Connect(this, &RetroMediaPanel::OnCacheChanged);

    OnEditorSelectionChanged();
    Refresh();
}

RetroMediaPanel::~RetroMediaPanel()
{
    m_grid->SetModel(nullptr);
}

// --- what it shows ------------------------------------------------------------------------------------

RetroMediaPanel::Target RetroMediaPanel::TargetForSelection() const
{
    GDDocument* document = m_editor.Documents().Current();
    for (GDObject* object : m_editor.Selection().Objects())
    {
        for (const GDObject* node = object; node != nullptr; node = node->Owner())
        {
            if (const auto* game = dynamic_cast<const RetroGame*>(node))
                return {Mode::Game, game->Id()};
            if (const auto* system = dynamic_cast<const RetroSystem*>(node))
                return {Mode::System, system->Id()};
            if (document != nullptr)
            {
                if (const auto* scrapedGame = dynamic_cast<const ScraperGame*>(node); scrapedGame != nullptr && document->Find(scrapedGame->GameRef().id) != nullptr)
                    return {Mode::Game, scrapedGame->GameRef().id};
                if (const auto* scrapedSystem = dynamic_cast<const ScraperSystem*>(node); scrapedSystem != nullptr && document->Find(scrapedSystem->SystemRef().id) != nullptr)
                    return {Mode::System, scrapedSystem->SystemRef().id};
            }
        }
    }
    return {};
}

void RetroMediaPanel::OnEditorSelectionChanged()
{
    if (m_pushing)
        return; // the person selected a cell: its node is selected in the editor, the panel stays on the game
    if (m_editor.Selection().Objects().empty())
    {
        SetTarget({});
        return;
    }
    const Target target = TargetForSelection();
    if (target.mode == Mode::None)
        return; // anything else: what is shown stays
    SetTarget(target);
}

void RetroMediaPanel::SetTarget(Target target)
{
    if (target.mode == m_mode && target.id == m_targetId)
        return;
    m_mode = target.mode;
    m_targetId = target.id;
    m_keptSlotId = UniqueId();
    m_keptNodeId = UniqueId();
    Refresh();
}

void RetroMediaPanel::ShowEmpty(const std::string& text)
{
    m_model.Clear();
    m_empty->SetText(text);
    m_empty->SetVisible(true);
    m_grid->SetVisible(false);
    InvalidateLayout();
    UpdateAddButton();
}

void RetroMediaPanel::Refresh()
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr)
    {
        m_mode = Mode::None;
        m_targetId = UniqueId();
        m_header->SetText("(no project)");
        ShowEmpty("No project is open.");
        return;
    }
    if (!RetroSystemTableService::HasTable())
    {
        m_header->SetText("(no system table)");
        ShowEmpty("The system table is not loaded, so the media cannot be shown.");
        return;
    }
    const auto root = ScrapeServices::ResolveCacheRoot(*document);
    const std::filesystem::path cacheRoot = root ? *root : std::filesystem::path();
    if (cacheRoot != m_availability.CacheRoot())
        m_availability.Reset(cacheRoot);

    // The cell that is selected stays selected.
    for (const int item : m_grid->SelectedItems())
        if (const MediaCell* cell = m_model.CellAt(item))
        {
            m_keptSlotId = cell->kind == MediaCell::Kind::Orphan ? UniqueId() : cell->slotId;
            m_keptNodeId = cell->nodeId;
        }

    ScrapedSlotResolver resolver(*document);
    GDObject* object = m_mode == Mode::None ? nullptr : document->Find(m_targetId);
    if (const auto* game = dynamic_cast<const RetroGame*>(object); game != nullptr && m_mode == Mode::Game)
    {
        ResolvedSlots resolved = resolver.ResolveGame(*game);
        const std::string systemId = resolved.systemId;
        m_header->SetText(std::format("{} ({})", std::string(game->Name()), systemId));
        // The mix cells: one for each mix configuration of the game's system, after the slots (the pictures are composed when painted).
        MixPlanBuilder mixBuilder(*document);
        m_model.SetGame(*game, std::move(resolved), MixCellBuilder::Build(mixBuilder, *game));
        if (m_model.ItemCount() == 0)
            ShowEmpty("The scraper configuration has no media for this game's system.");
    }
    else if (const auto* system = dynamic_cast<const RetroSystem*>(object); system != nullptr && m_mode == Mode::System)
    {
        ResolvedSlots resolved = resolver.ResolveSystem(*system);
        m_header->SetText(std::format("{}: system media", std::string(system->Name())));
        m_model.SetSystem(std::move(resolved));
        if (m_model.ItemCount() == 0)
            ShowEmpty("The scraper configuration has no system media for this system.");
    }
    else
    {
        m_mode = Mode::None;
        m_targetId = UniqueId();
        m_header->SetText("(nothing selected)");
        ShowEmpty("Select a game or a system in the project tree to see its media.");
        return;
    }
    if (m_model.ItemCount() > 0)
    {
        m_empty->SetVisible(false);
        m_grid->SetVisible(true);
        InvalidateLayout();
        int item = m_model.ItemOfSlot(m_keptSlotId);
        if (item < 0)
            item = m_model.ItemOfNode(m_keptNodeId);
        if (item >= 0)
        {
            const FlagScope syncing(m_syncing);
            m_grid->SetSelectedItems({item});
        }
    }
    UpdateAddButton();
}

void RetroMediaPanel::InvalidateCache()
{
    m_availability.Reset(m_availability.CacheRoot());
    Refresh();
}

void RetroMediaPanel::OnStackChanged()
{
    Refresh();
}

void RetroMediaPanel::OnDocumentOpened(GDDocument& document)
{
    (void)document;
    m_mode = Mode::None;
    m_targetId = UniqueId();
    OnEditorSelectionChanged();
    Refresh();
}

void RetroMediaPanel::OnDocumentClosing(GDDocument& document)
{
    (void)document;
    // The cells point into the project that is going away.
    m_mode = Mode::None;
    m_targetId = UniqueId();
    m_availability.Reset({});
    m_header->SetText("(no project)");
    ShowEmpty("No project is open.");
}

void RetroMediaPanel::OnCacheChanged()
{
    InvalidateCache();
}

void RetroMediaPanel::SetCellWidth(int width)
{
    width = std::clamp(width, MinCellWidth, MaxCellWidth);
    m_slider->SetValue(width);
    m_sizeLabel->SetText(std::format("{} px", width));
    m_model.SetCellWidth(width);
    RetroViewSettings::SetInt(m_editor, CellWidthKey, width);
}

void RetroMediaPanel::OnSizeChanged(double value)
{
    const int width = static_cast<int>(value);
    m_sizeLabel->SetText(std::format("{} px", width));
    m_model.SetCellWidth(width);
}

void RetroMediaPanel::OnSizeReleased()
{
    RetroViewSettings::SetInt(m_editor, CellWidthKey, static_cast<int>(m_slider->Value()));
}

// --- the cells -------------------------------------------------------------------------------------------

void RetroMediaPanel::OnGridSelectionChanged()
{
    if (m_syncing)
        return;
    const std::vector<int> items = m_grid->SelectedItems();
    if (items.empty())
        return;
    SelectItemNode(items.front());
}

void RetroMediaPanel::SelectItemNode(int item)
{
    const MediaCell* cell = m_model.CellAt(item);
    GDDocument* document = m_editor.Documents().Current();
    if (cell == nullptr || document == nullptr || cell->nodeId.IsNull())
        return;
    m_keptSlotId = cell->kind == MediaCell::Kind::Orphan ? UniqueId() : cell->slotId;
    m_keptNodeId = cell->nodeId;
    GDObject* node = document->Find(cell->nodeId);
    if (node == nullptr)
        return;
    const FlagScope pushing(m_pushing);
    m_editor.Selection().Set({node});
}

bool RetroMediaPanel::IsMixCell(int item) const
{
    const MediaCell* cell = m_model.CellAt(item);
    return cell != nullptr && cell->kind == MediaCell::Kind::Mix;
}

void RetroMediaPanel::SetMixEditor(RetroMixEditorPanel* editor)
{
    m_mixEditor = editor;
}

void RetroMediaPanel::OnItemActivated(int item)
{
    if (IsMixCell(item))
        (void)EditMix(item);
    else
        (void)ViewAlternatives(item);
}

bool RetroMediaPanel::CanEditMix(int item) const
{
    const MediaCell* cell = m_model.CellAt(item);
    const MixCell* mix = cell != nullptr ? m_model.MixOf(*cell) : nullptr;
    return mix != nullptr && !mix->mixId.IsNull() && m_mixEditor != nullptr && m_mode == Mode::Game && m_editor.Documents().Current() != nullptr;
}

bool RetroMediaPanel::EditMix(int item)
{
    if (!CanEditMix(item))
        return false;
    const MixCell mix = *m_model.MixOf(*m_model.CellAt(item));
    // The mix cell selects its configuration in the tree (SelectItemNode); the Mix tab then shows its mix, here with this game as the preview.
    SelectItemNode(item);
    (void)m_mixEditor->ShowMix(mix.mixId, mix.gameId);
    m_editor.ShowPanel(RetroMixEditorPanel::PanelId, false);
    return true;
}

bool RetroMediaPanel::CanChange() const
{
    return m_editor.Documents().Current() != nullptr && !m_scrape.IsBusy();
}

bool RetroMediaPanel::CanViewAlternatives(int item) const
{
    const MediaCell* cell = m_model.CellAt(item);
    if (cell == nullptr || m_editor.Documents().Current() == nullptr || m_alternatives != nullptr || cell->kind == MediaCell::Kind::Mix)
        return false;
    return !(cell->kind == MediaCell::Kind::Orphan && m_mode == Mode::System);
}

bool RetroMediaPanel::CanUseLocalImage(int item) const
{
    const MediaCell* cell = m_model.CellAt(item);
    // A video or a manual takes no local image: nothing here can tell whether a file is the right video, and pictures are what the dialog is for.
    if (cell == nullptr || !CanChange() || m_alternatives != nullptr || cell->kind == MediaCell::Kind::Mix || cell->fileKind != MediaKind::Picture)
        return false;
    return !(cell->kind == MediaCell::Kind::Orphan && m_mode == Mode::System);
}

bool RetroMediaPanel::CanOpenFile(int item) const
{
    const MediaCell* cell = m_model.CellAt(item);
    if (m_opener == nullptr || cell == nullptr || cell->kind == MediaCell::Kind::Mix || !cell->resolved || cell->file.empty())
        return false;
    std::error_code code;
    return std::filesystem::is_regular_file(cell->file, code);
}

bool RetroMediaPanel::OpenInDefaultProgram(int item)
{
    if (!CanOpenFile(item))
        return false;
    const std::filesystem::path file = m_model.CellAt(item)->file;
    const std::expected<void, Error> opened = m_opener->Open(file);
    if (!opened)
    {
        ShowError("Open in Default Program", std::string(opened.error().Message()));
        return false;
    }
    m_editor.ShowStatusMessage("Opened " + Path::ToUtf8(file.filename()));
    return true;
}

bool RetroMediaPanel::ShowInFolder(int item)
{
    if (!CanOpenFile(item))
        return false;
    const std::expected<void, Error> shown = m_opener->ShowInFolder(m_model.CellAt(item)->file);
    if (!shown)
    {
        ShowError("Show in Folder", std::string(shown.error().Message()));
        return false;
    }
    return true;
}

bool RetroMediaPanel::CanLock(int item) const
{
    const MediaCell* cell = m_model.CellAt(item);
    return cell != nullptr && cell->lockable && !cell->locked && CanChange() && m_alternatives == nullptr;
}

bool RetroMediaPanel::CanUnlock(int item) const
{
    const MediaCell* cell = m_model.CellAt(item);
    return cell != nullptr && cell->lockable && cell->locked && CanChange() && m_alternatives == nullptr;
}

bool RetroMediaPanel::CanScrapeGame() const
{
    return m_mode == Mode::Game && m_alternatives == nullptr && m_scrape.CanScrapeGameOf();
}

bool RetroMediaPanel::CanAddLocalMedia() const
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr || m_mode == Mode::None || !CanChange() || m_alternatives != nullptr || m_addDialog != nullptr)
        return false;
    GDObject* object = document->Find(m_targetId);
    if (const auto* game = dynamic_cast<const RetroGame*>(object); game != nullptr && m_mode == Mode::Game)
        return !LocalMedia::MissingGameTypes(*game).empty();
    if (const auto* system = dynamic_cast<const RetroSystem*>(object); system != nullptr && m_mode == Mode::System)
        return !LocalMedia::MissingSystemTypes(*system).empty();
    return false;
}

void RetroMediaPanel::UpdateAddButton()
{
    m_addLocalButton->SetEnabled(CanAddLocalMedia());
}

bool RetroMediaPanel::AddLocalMedia()
{
    if (!CanAddLocalMedia())
        return false;
    m_addDialog = m_editor.Application().AddWindow(std::make_unique<RetroAddLocalMediaDialog>(m_editor, m_targetId, m_mode == Mode::System));
    m_addDialogClosed = m_addDialog->Closed.Connect(this, &RetroMediaPanel::OnAddLocalClosed);
    m_addDialog->Open();
    UpdateAddButton();
    return true;
}

void RetroMediaPanel::OnAddLocalClosed(GDEDialogResult result)
{
    (void)result;
    m_addDialog = nullptr;
    // A node that was added went through the stack, which refreshed the cells; the new record is in the cache.
    InvalidateCache();
}

// --- the actions --------------------------------------------------------------------------------------------

bool RetroMediaPanel::ViewAlternatives(int item)
{
    const MediaCell* cell = m_model.CellAt(item);
    if (!CanViewAlternatives(item))
        return false;
    RetroAlternativesTarget target;
    target.ownerId = m_targetId;
    if (cell->kind == MediaCell::Kind::SystemSlot)
    {
        target.kind = RetroAlternativesTarget::Kind::SystemSlot;
        target.slotId = cell->slotId;
    }
    else if (cell->kind == MediaCell::Kind::GameSlot)
    {
        target.kind = RetroAlternativesTarget::Kind::GameSlot;
        target.slotId = cell->slotId;
    }
    else
    {
        target.kind = RetroAlternativesTarget::Kind::GameNode;
        target.nodeId = cell->nodeId;
    }
    m_alternatives = m_editor.Application().AddWindow(std::make_unique<RetroAlternativesDialog>(m_editor, m_scrape, target));
    m_alternativesClosed = m_alternatives->Closed.Connect(this, &RetroMediaPanel::OnAlternativesClosed);
    m_alternatives->Open();
    return true;
}

void RetroMediaPanel::OnAlternativesClosed(GDEDialogResult result)
{
    (void)result;
    m_alternatives = nullptr;
    // A search may have added pictures to the cache (the project did not change unless a picture was chosen).
    InvalidateCache();
}

void RetroMediaPanel::UseLocalImage(int item, bool makePreferred)
{
    const MediaCell* cell = m_model.CellAt(item);
    if (!CanUseLocalImage(item))
        return;
    m_askSlotId = cell->kind == MediaCell::Kind::Orphan ? UniqueId() : cell->slotId;
    m_askNodeId = cell->nodeId;
    m_askPreferred = makePreferred;
    m_fileDialog = std::make_unique<GDEFileDialog>(GDEFileDialog::Mode::OpenFile);
    m_fileDialog->SetTitle(makePreferred ? "Use Local Image and Make Preferred" : "Use Local Image");
    m_fileDialog->SetFilters({{"Images", "png;jpg;jpeg;gif;bmp;tga;webp;svg"}, {"All files", "*"}});
    m_fileDialog->Accepted.Connect(this, &RetroMediaPanel::OnFileChosen);
    m_fileDialog->Cancelled.Connect(this, &RetroMediaPanel::OnFileCancelled);
    m_fileDialog->Open(&m_editor.MainWindow());
}

void RetroMediaPanel::OnFileCancelled() {}

void RetroMediaPanel::OnFileChosen(const std::vector<std::filesystem::path>& files)
{
    if (files.empty())
        return;
    int item = m_model.ItemOfSlot(m_askSlotId);
    if (item < 0)
        item = m_model.ItemOfNode(m_askNodeId);
    if (item < 0)
    {
        ShowError("Use Local Image", "The slot is not there any more, so the image was not used");
        return;
    }
    (void)UseLocalImageFile(item, files.front(), m_askPreferred);
}

bool RetroMediaPanel::UseLocalImageFile(int item, const std::filesystem::path& file, bool makePreferred)
{
    const MediaCell* cell = m_model.CellAt(item);
    GDDocument* document = m_editor.Documents().Current();
    const std::string command = makePreferred ? "Use Local Image and Make Preferred" : "Use Local Image";
    if (cell == nullptr || document == nullptr)
        return false;
    if (!CanUseLocalImage(item))
    {
        ShowError(command, m_scrape.IsBusy() ? "A job is running; try again when it has ended"
                           : cell->fileKind != MediaKind::Picture ? "A video or a manual cannot be replaced by a local image; scrape it again"
                                                                  : "This image cannot be replaced from here");
        return false;
    }
    const RetroSystemTable& table = RetroSystemTableService::Table();
    GDCommandStack& stack = m_editor.Stack();
    const MediaCell copy = *cell;
    std::expected<SelectionResult, Error> result = std::unexpected(Error("Nothing was changed"));
    if (copy.kind == MediaCell::Kind::SystemSlot)
    {
        if (const auto* system = dynamic_cast<const RetroSystem*>(document->Find(m_targetId)))
            result = LocalMedia::UseForSystemSlot(*document, stack, table, *system, copy.slotId, file, makePreferred);
    }
    else if (const auto* game = dynamic_cast<const RetroGame*>(document->Find(m_targetId)))
    {
        if (copy.kind == MediaCell::Kind::GameSlot)
            result = LocalMedia::UseForGameSlot(*document, stack, table, *game, copy.slotId, file, makePreferred);
        else if (auto* node = dynamic_cast<ScraperGameMedia*>(document->Find(copy.nodeId)))
            result = LocalMedia::UseForGameNode(*document, stack, table, *game, *node, file, makePreferred);
    }
    if (!result)
    {
        ShowError(command, std::string(result.error().Message()));
        return false;
    }
    const std::string text = std::format("{}: {} used for {}", command, Path::ToUtf8(file.filename()), copy.label);
    Log::Info() << text;
    m_editor.ShowStatusMessage(text);
    InvalidateCache();
    return true;
}

bool RetroMediaPanel::SetLocked(int item, bool locked)
{
    const MediaCell* cell = m_model.CellAt(item);
    GDDocument* document = m_editor.Documents().Current();
    if (cell == nullptr || document == nullptr || !(locked ? CanLock(item) : CanUnlock(item)))
        return false;
    auto* node = dynamic_cast<ScraperGameMedia*>(document->Find(cell->nodeId));
    if (node == nullptr)
        return false;
    const std::expected<bool, Error> changed = MediaSelection::SetLocked(*document, m_editor.Stack(), *node, locked);
    if (!changed)
    {
        ShowError(locked ? "Lock" : "Unlock", std::string(changed.error().Message()));
        return false;
    }
    return *changed;
}

void RetroMediaPanel::ScrapeGame()
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr || !CanScrapeGame())
        return;
    if (const auto* game = dynamic_cast<const RetroGame*>(document->Find(m_targetId)))
        m_scrape.ScrapeGameOf(*game);
}

// --- files dropped on a cell ----------------------------------------------------------------------------------

bool RetroMediaPanel::IsImageFile(const std::string& path) const
{
    std::string extension = Path::FromUtf8(path).extension().string();
    std::ranges::transform(extension, extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".gif" || extension == ".bmp" || extension == ".tga" ||
           extension == ".webp" || extension == ".svg";
}

bool RetroMediaPanel::OnFilesDropped(const GDEFileDropEvent& event)
{
    if (event.paths.empty() || m_model.ItemCount() == 0 || !m_grid->IsVisibleEffective())
        return false;
    const int item = m_grid->ItemAt(m_grid->MapFromWindow(event.windowPosition));
    if (item < 0)
        return false; // empty space: nothing happens
    // The first image file; when none of them looks like one, the first file, so that the error says what is wrong with it.
    std::string chosen = event.paths.front();
    for (const std::string& path : event.paths)
        if (IsImageFile(path))
        {
            chosen = path;
            break;
        }
    (void)UseLocalImageFile(item, Path::FromUtf8(chosen), false);
    return true;
}

void RetroMediaPanel::OnPaintOverlay(GDEPaintContext& context)
{
    GDEWidget::OnPaintOverlay(context);
    if (IsFileDragOver() && m_grid->IsVisible())
        context.DrawPart("Focus.Ring", GDEWidgetState::Normal, m_grid->Geometry());
}

// --- the context menu ---------------------------------------------------------------------------------------------

void RetroMediaPanel::OnContextMenuRequested(int item, GDEPoint globalPosition)
{
    GDEWindow* window = Window();
    if (window == nullptr || m_model.ItemCount() == 0)
        return;
    m_menuItem = item;
    GDEMenuModel model;
    BuildMenu("RetroMediaContext", model);
    const GDERect origin = window->GlobalGeometry();
    GDEPopupMenu::Open(*window, {globalPosition.x - origin.x, globalPosition.y - origin.y}, model, this, "RetroMediaContext");
}

void RetroMediaPanel::BuildMenu(std::string_view menuName, GDEMenuModel& model)
{
    (void)menuName;
    BuildMenuFor(m_menuItem, model);
}

void RetroMediaPanel::BuildMenuFor(int item, GDEMenuModel& model)
{
    if (IsMixCell(item))
    {
        // A mix cell has no alternatives, no local image and no lock: it is the picture of a mix, made from the other cells.
        model.AddCustom("&Edit Mix", TagEditMix, false, CanEditMix(item));
        model.AddSeparator();
        // The picture of a mix is composed in memory and has no file: the two entries are there, disabled (the menu has no place for a reason).
        model.AddCustom("&Open in Default Program", TagOpen, false, false);
        model.AddCustom("Show in &Folder", TagShowInFolder, false, false);
        model.AddSeparator();
        model.AddCustom("&Scrape Game", TagScrapeGame, false, CanScrapeGame());
        return;
    }
    model.AddCustom("View &Alternatives...", TagViewAlternatives, false, CanViewAlternatives(item));
    model.AddSeparator();
    model.AddCustom("Use &Local Image...", TagUseLocal, false, CanUseLocalImage(item));
    model.AddCustom("Use Local Image and Make &Preferred...", TagUseLocalPreferred, false, CanUseLocalImage(item));
    model.AddCustom("&Add Local Media...", TagAddLocalMedia, false, CanAddLocalMedia());
    // Every cell that shows a file has these two (enabled when the file exists): for a picture this is how it is looked at in full size.
    model.AddSeparator();
    model.AddCustom("&Open in Default Program", TagOpen, false, CanOpenFile(item));
    model.AddCustom("Show in &Folder", TagShowInFolder, false, CanOpenFile(item));
    model.AddSeparator();
    model.AddCustom("L&ock", TagLock, false, CanLock(item));
    model.AddCustom("&Unlock", TagUnlock, false, CanUnlock(item));
    model.AddSeparator();
    model.AddCustom("&Scrape Game", TagScrapeGame, false, CanScrapeGame());
}

void RetroMediaPanel::ExecuteCustomItem(std::string_view menuName, int tag)
{
    (void)menuName;
    switch (tag)
    {
    case TagViewAlternatives:
        (void)ViewAlternatives(m_menuItem);
        break;
    case TagUseLocal:
        UseLocalImage(m_menuItem, false);
        break;
    case TagUseLocalPreferred:
        UseLocalImage(m_menuItem, true);
        break;
    case TagLock:
        (void)SetLocked(m_menuItem, true);
        break;
    case TagUnlock:
        (void)SetLocked(m_menuItem, false);
        break;
    case TagScrapeGame:
        ScrapeGame();
        break;
    case TagAddLocalMedia:
        (void)AddLocalMedia();
        break;
    case TagOpen:
        (void)OpenInDefaultProgram(m_menuItem);
        break;
    case TagShowInFolder:
        (void)ShowInFolder(m_menuItem);
        break;
    case TagEditMix:
        (void)EditMix(m_menuItem);
        break;
    default:
        break;
    }
}

// --- errors ---------------------------------------------------------------------------------------------------------

void RetroMediaPanel::ShowError(const std::string& command, const std::string& text)
{
    Log::Error() << command << ": " << text;
    m_lastError = command + ": " + text;
    m_editor.ShowStatusMessage(m_lastError);
    if (m_message != nullptr)
    {
        m_message->AppendMessage(text);
        return;
    }
    m_message = m_editor.Application().AddWindow(std::make_unique<GDEMessageDialog>(m_editor.MainWindow(), command, GDEMessageIcon::Error, text));
    m_message->AddButton("Close", GDEDialogResult::Close, true);
    m_messageClosed = m_message->Closed.Connect(this, &RetroMediaPanel::OnMessageClosed);
    m_message->Open();
}

void RetroMediaPanel::OnMessageClosed(GDEDialogResult result)
{
    (void)result;
    m_message = nullptr;
}

} // namespace RetroManager
