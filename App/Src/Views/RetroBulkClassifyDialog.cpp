#include "Views/RetroBulkClassifyDialog.h"

#include <algorithm>
#include <cctype>
#include <format>

#include "Application/GDEApplication.h"
#include "Application/GDEEditorApplication.h"
#include "Data/Games/RetroGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Layout/GDEBoxLayout.h"
#include "Log.h"
#include "Menus/GDEMenuModel.h"
#include "Menus/GDEPopupMenu.h"
#include "Path.h"
#include "Scraper/Media/LocalMedia.h"
#include "Scraper/Media/MediaFileCheck.h"
#include "Scraper/Media/MediaSelection.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Systems/RetroSystemTableService.h"
#include "Views/RetroAlternativesDialog.h"
#include "Views/RetroBulkClassifyGridView.h"
#include "Views/RetroScrapeCommands.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDEDropdown.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDEWidgetSupport.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

GDEThumbnailCacheOptions ThumbnailOptions()
{
    GDEThumbnailCacheOptions options;
    options.maxWidth = RetroBulkClassifyDialog::CellWidth * 2;
    options.maxHeight = RetroBulkClassifyDialog::CellWidth * 2;
    return options;
}

constexpr BulkClassifyFilter Filters[] = {BulkClassifyFilter::All, BulkClassifyFilter::Missing, BulkClassifyFilter::HasAlternatives, BulkClassifyFilter::NotLocked};

} // namespace

RetroBulkClassifyDialog::RetroBulkClassifyDialog(GDEEditorApplication& editor, RetroScrapeCommands& scrape, std::vector<UniqueId> gameIds, std::string title)
    : GDEDialog(editor.MainWindow(), title.empty() ? "Bulk Classify" : "Bulk Classify - " + title, {1120.0f, 780.0f}),
      m_editor(editor),
      m_scrape(scrape),
      m_document(editor.Documents().Current()),
      m_gameIds(std::move(gameIds)),
      m_thumbnails(editor.Application().Workers(), ThumbnailOptions()),
      m_availability(RetroSystemTableService::Table()),
      m_model(m_thumbnails, m_availability)
{
    m_model.SetCellWidth(CellWidth);

    auto body = std::make_unique<GDEWidget>("retroBulkClassifyBody");
    auto bodyLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = bodyLayout.get();
    body->SetLayout(std::move(bodyLayout));

    auto* top = body->AddChild(std::make_unique<GDEWidget>("retroBulkClassifyTop"));
    auto topLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Horizontal);
    GDEBoxLayout* topRow = topLayout.get();
    top->SetLayout(std::move(topLayout));
    auto* slotCaption = top->AddChild(std::make_unique<GDELabel>("Slot:"));
    m_slotChooser = top->AddChild(std::make_unique<GDEDropdown>());
    m_slotChooser->SetToolTip("The image slot to look at, for every game");
    auto* filterCaption = top->AddChild(std::make_unique<GDELabel>("Show:"));
    m_filterChooser = top->AddChild(std::make_unique<GDEDropdown>());
    m_filterChooser->SetToolTip("All games, only those with no image, only those that have other pictures to choose from, or only those whose image is not locked");
    topRow->AddWidget(slotCaption, 0.0f);
    topRow->AddWidget(m_slotChooser, 1.0f);
    topRow->AddWidget(filterCaption, 0.0f);
    topRow->AddWidget(m_filterChooser, 1.0f);
    column->AddWidget(top, 0.0f);

    auto grid = std::make_unique<RetroBulkClassifyGridView>();
    m_grid = grid.get();
    body->AddChild(std::move(grid));
    m_grid->SetSelectionMode(GDESelectionMode::Single);
    m_grid->SetModel(&m_model);
    column->AddWidget(m_grid, 1.0f);

    auto* bottom = body->AddChild(std::make_unique<GDEWidget>("retroBulkClassifyPager"));
    auto bottomLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Horizontal);
    GDEBoxLayout* bottomRow = bottomLayout.get();
    bottom->SetLayout(std::move(bottomLayout));
    m_prev = bottom->AddChild(std::make_unique<GDEButton>("Prev"));
    m_prev->SetToolTip("The previous page (Page Up)");
    m_pageLabel = bottom->AddChild(std::make_unique<GDELabel>());
    m_pageLabel->SetTextAlignment(GDEAlignment::Center);
    m_next = bottom->AddChild(std::make_unique<GDEButton>("Next"));
    m_next->SetToolTip("The next page (Page Down)");
    bottomRow->AddWidget(m_prev, 0.0f);
    bottomRow->AddWidget(m_pageLabel, 1.0f);
    bottomRow->AddWidget(m_next, 0.0f);
    column->AddWidget(bottom, 0.0f);
    SetContent(std::move(body));

    m_close = AddButton("Close", GDEDialogResult::Close, true);

    // The cache, the games, the slots.
    if (m_document != nullptr)
    {
        const auto root = ScrapeServices::ResolveCacheRoot(*m_document);
        m_availability.Reset(root ? *root : std::filesystem::path());
        MediaFileCheck files(true);
        ScrapedSlotResolver resolver(*m_document, &files);
        m_slots = BulkClassifyList::SlotsFor(resolver, Games());
    }
    std::vector<std::string> slotNames;
    for (const BulkClassifySlot& slot : m_slots)
        slotNames.push_back(slot.name);
    m_slotChooser->SetItems(std::move(slotNames));
    std::vector<std::string> filterNames;
    for (const BulkClassifyFilter filter : Filters)
        filterNames.push_back(BulkClassifyList::FilterName(filter));
    m_filterChooser->SetItems(std::move(filterNames));
    m_slotChooser->SetCurrentIndex(m_slots.empty() ? -1 : 0);
    m_filterChooser->SetCurrentIndex(0);
    m_slotId = m_slots.empty() ? UniqueId() : m_slots.front().slotId;

    m_slotChooser->CurrentIndexChanged.Connect(this, &RetroBulkClassifyDialog::OnSlotChosen);
    m_filterChooser->CurrentIndexChanged.Connect(this, &RetroBulkClassifyDialog::OnFilterChosen);
    m_prev->Clicked.Connect(this, &RetroBulkClassifyDialog::OnPrevClicked);
    m_next->Clicked.Connect(this, &RetroBulkClassifyDialog::OnNextClicked);
    m_close->Clicked.Connect(this, &RetroBulkClassifyDialog::OnCloseClicked);
    m_grid->PageRequested.Connect(this, &RetroBulkClassifyDialog::OnPageRequested);
    m_grid->ItemActivated.Connect(this, &RetroBulkClassifyDialog::OnItemActivated);
    m_grid->ContextMenuRequested.Connect(this, &RetroBulkClassifyDialog::OnContextMenuRequested);
    m_grid->FilesDroppedOn.Connect(this, &RetroBulkClassifyDialog::OnFilesDropped);
    m_editor.Stack().Changed.Connect(this, &RetroBulkClassifyDialog::OnStackChanged);
    m_editor.Documents().DocumentClosing.Connect(this, &RetroBulkClassifyDialog::OnDocumentClosing);
    m_scrape.CacheChanged.Connect(this, &RetroBulkClassifyDialog::OnCacheChanged);

    RebuildList();
}

RetroBulkClassifyDialog::~RetroBulkClassifyDialog()
{
    m_grid->SetModel(nullptr);
}

// --- the list and the page ----------------------------------------------------------------------------------

std::vector<const RetroGame*> RetroBulkClassifyDialog::Games() const
{
    std::vector<const RetroGame*> games;
    if (m_document == nullptr)
        return games;
    games.reserve(m_gameIds.size());
    for (const UniqueId& id : m_gameIds)
        if (const auto* game = dynamic_cast<const RetroGame*>(m_document->Find(id)))
            games.push_back(game);
    return games;
}

int RetroBulkClassifyDialog::PageCount() const
{
    const int count = static_cast<int>(m_entries.size());
    return std::max(1, (count + PageSize - 1) / PageSize);
}

UniqueId RetroBulkClassifyDialog::CurrentSlotId() const
{
    return m_slotId;
}

void RetroBulkClassifyDialog::RebuildList()
{
    m_entries.clear();
    if (m_document != nullptr && !m_slotId.IsNull())
    {
        MediaFileCheck files(true);
        ScrapedSlotResolver resolver(*m_document, &files);
        m_entries = BulkClassifyList::Filter(resolver, &m_availability, Games(), m_slotId, m_filter);
    }
    m_page = std::clamp(m_page, 0, PageCount() - 1);
    BuildPage();
}

void RetroBulkClassifyDialog::BuildPage()
{
    // The cell that is selected stays selected while its game is on the page.
    for (const int item : m_grid->SelectedItems())
        if (const auto* entry = m_model.ItemAt(item))
            m_keptGameId = entry->gameId;
    std::vector<RetroBulkClassifyModel::Item> items;
    if (m_document != nullptr)
    {
        ScrapedSlotResolver resolver(*m_document);
        const std::size_t first = static_cast<std::size_t>(m_page) * PageSize;
        for (std::size_t i = first; i < std::min(m_entries.size(), first + PageSize); ++i)
        {
            const auto* game = dynamic_cast<const RetroGame*>(m_document->Find(m_entries[i]));
            if (game == nullptr)
                continue;
            RetroBulkClassifyModel::Item item;
            item.gameId = game->Id();
            item.resolved = resolver.ResolveGame(*game, true);
            if (!BulkClassifyList::CellFor(item.resolved, *game, m_slotId, item.cell))
                continue;
            items.push_back(std::move(item));
        }
    }
    m_model.SetItems(std::move(items), m_document);
    const int kept = m_model.ItemOfGame(m_keptGameId);
    if (kept >= 0)
        m_grid->SetSelectedItems({kept});
    UpdatePager();
}

void RetroBulkClassifyDialog::UpdatePager()
{
    const int games = static_cast<int>(m_entries.size());
    if (games == 0)
        m_pageLabel->SetText(m_slots.empty() ? "No slot of the scraper configuration applies to these games" : "No games");
    else
        m_pageLabel->SetText(std::format("Page {} of {}, {} {}", m_page + 1, PageCount(), games, games == 1 ? "game" : "games"));
    m_prev->SetEnabled(m_page > 0);
    m_next->SetEnabled(m_page + 1 < PageCount());
}

void RetroBulkClassifyDialog::SetSlot(int index)
{
    m_slotChooser->SetCurrentIndex(index);
}

void RetroBulkClassifyDialog::SetFilter(BulkClassifyFilter filter)
{
    for (int i = 0; i < 4; ++i)
        if (Filters[i] == filter)
            m_filterChooser->SetCurrentIndex(i);
}

void RetroBulkClassifyDialog::OnSlotChosen(int index)
{
    if (index < 0 || index >= static_cast<int>(m_slots.size()))
        return;
    m_slotId = m_slots[static_cast<std::size_t>(index)].slotId;
    m_page = 0;
    m_keptGameId = UniqueId();
    RebuildList();
}

void RetroBulkClassifyDialog::OnFilterChosen(int index)
{
    if (index < 0 || index >= 4)
        return;
    m_filter = Filters[index];
    m_page = 0;
    m_keptGameId = UniqueId();
    RebuildList();
}

void RetroBulkClassifyDialog::GoToPage(int page)
{
    page = std::clamp(page, 0, PageCount() - 1);
    if (page == m_page)
        return;
    m_page = page;
    BuildPage();
}

void RetroBulkClassifyDialog::Refresh()
{
    RebuildList();
}

void RetroBulkClassifyDialog::InvalidateCache()
{
    m_availability.Reset(m_availability.CacheRoot());
    RebuildList();
}

void RetroBulkClassifyDialog::OnStackChanged()
{
    RebuildList();
}

void RetroBulkClassifyDialog::OnCacheChanged()
{
    InvalidateCache();
}

void RetroBulkClassifyDialog::OnDocumentClosing(GDDocument& document)
{
    if (&document != m_document)
        return;
    m_document = nullptr;
    m_model.SetItems({}, nullptr);
    GDEDialog::Close(GDEDialogResult::Close);
}

// --- what a cell may do ------------------------------------------------------------------------------------

bool RetroBulkClassifyDialog::CanChange() const
{
    return m_document != nullptr && !m_scrape.IsBusy() && m_alternatives == nullptr;
}

bool RetroBulkClassifyDialog::CanViewAlternatives(int item) const
{
    return m_model.ItemAt(item) != nullptr && m_document != nullptr && m_alternatives == nullptr;
}

bool RetroBulkClassifyDialog::CanUseLocalImage(int item) const
{
    return m_model.ItemAt(item) != nullptr && CanChange();
}

bool RetroBulkClassifyDialog::CanLock(int item) const
{
    const auto* entry = m_model.ItemAt(item);
    return entry != nullptr && entry->cell.lockable && !entry->cell.locked && CanChange();
}

bool RetroBulkClassifyDialog::CanUnlock(int item) const
{
    const auto* entry = m_model.ItemAt(item);
    return entry != nullptr && entry->cell.lockable && entry->cell.locked && CanChange();
}

// --- the actions ----------------------------------------------------------------------------------------------

bool RetroBulkClassifyDialog::ViewAlternatives(int item)
{
    const auto* entry = m_model.ItemAt(item);
    if (entry == nullptr || !CanViewAlternatives(item))
        return false;
    RetroAlternativesTarget target;
    target.kind = RetroAlternativesTarget::Kind::GameSlot;
    target.ownerId = entry->gameId;
    target.slotId = entry->cell.slotId;
    m_alternatives = m_editor.Application().AddWindow(std::make_unique<RetroAlternativesDialog>(m_editor, m_scrape, target, this));
    m_alternativesClosed = m_alternatives->Closed.Connect(this, &RetroBulkClassifyDialog::OnAlternativesClosed);
    m_alternatives->Open();
    return true;
}

void RetroBulkClassifyDialog::OnAlternativesClosed(GDEDialogResult result)
{
    (void)result;
    m_alternatives = nullptr;
    // A search may have added pictures to the cache (the project did not change unless a picture was chosen: then the stack already told us).
    InvalidateCache();
}

void RetroBulkClassifyDialog::UseLocalImage(int item, bool makePreferred)
{
    const auto* entry = m_model.ItemAt(item);
    if (entry == nullptr || !CanUseLocalImage(item))
        return;
    m_askGameId = entry->gameId;
    m_askPreferred = makePreferred;
    m_fileDialog = std::make_unique<GDEFileDialog>(GDEFileDialog::Mode::OpenFile);
    m_fileDialog->SetTitle(makePreferred ? "Use Local Image and Make Preferred" : "Use Local Image");
    m_fileDialog->SetFilters({{"Images", "png;jpg;jpeg;gif;bmp;tga;webp;svg"}, {"All files", "*"}});
    m_fileDialog->Accepted.Connect(this, &RetroBulkClassifyDialog::OnFileChosen);
    m_fileDialog->Cancelled.Connect(this, &RetroBulkClassifyDialog::OnFileCancelled);
    m_fileDialog->Open(this);
}

void RetroBulkClassifyDialog::OnFileChosen(const std::vector<std::filesystem::path>& files)
{
    if (files.empty())
        return;
    const int item = m_model.ItemOfGame(m_askGameId);
    if (item < 0)
    {
        ShowError("Use Local Image", "The game is not on the page any more, so the image was not used");
        return;
    }
    (void)UseLocalImageFile(item, files.front(), m_askPreferred);
}

bool RetroBulkClassifyDialog::UseLocalImageFile(int item, const std::filesystem::path& file, bool makePreferred)
{
    const auto* entry = m_model.ItemAt(item);
    const std::string command = makePreferred ? "Use Local Image and Make Preferred" : "Use Local Image";
    if (entry == nullptr || m_document == nullptr)
        return false;
    if (!CanUseLocalImage(item))
    {
        ShowError(command, m_scrape.IsBusy() ? "A job is running; try again when it has ended" : "This image cannot be replaced from here");
        return false;
    }
    const auto* game = dynamic_cast<const RetroGame*>(m_document->Find(entry->gameId));
    if (game == nullptr)
        return false;
    const std::string label = entry->cell.label;
    const std::expected<SelectionResult, Error> result = LocalMedia::UseForGameSlot(*m_document, m_editor.Stack(), RetroSystemTableService::Table(), *game,
                                                                                      entry->cell.slotId, file, makePreferred);
    if (!result)
    {
        ShowError(command, std::string(result.error().Message()));
        return false;
    }
    const std::string text = std::format("{}: {} used for {}", command, Path::ToUtf8(file.filename()), label);
    Log::Info() << text;
    m_editor.ShowStatusMessage(text);
    InvalidateCache();
    return true;
}

bool RetroBulkClassifyDialog::SetLocked(int item, bool locked)
{
    const auto* entry = m_model.ItemAt(item);
    if (entry == nullptr || m_document == nullptr || !(locked ? CanLock(item) : CanUnlock(item)))
        return false;
    auto* node = dynamic_cast<ScraperGameMedia*>(m_document->Find(entry->cell.nodeId));
    if (node == nullptr)
        return false;
    const std::expected<bool, Error> changed = MediaSelection::SetLocked(*m_document, m_editor.Stack(), *node, locked);
    if (!changed)
    {
        ShowError(locked ? "Lock" : "Unlock", std::string(changed.error().Message()));
        return false;
    }
    return *changed;
}

bool RetroBulkClassifyDialog::IsImageFile(const std::string& path) const
{
    std::string extension = Path::FromUtf8(path).extension().string();
    std::ranges::transform(extension, extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".gif" || extension == ".bmp" || extension == ".tga" ||
           extension == ".webp" || extension == ".svg";
}

void RetroBulkClassifyDialog::OnFilesDropped(int item, const std::vector<std::string>& paths)
{
    if (paths.empty())
        return;
    // The first image file; when none of them looks like one, the first file, so that the error says what is wrong with it.
    std::string chosen = paths.front();
    for (const std::string& path : paths)
        if (IsImageFile(path))
        {
            chosen = path;
            break;
        }
    (void)UseLocalImageFile(item, Path::FromUtf8(chosen), false);
}

// --- the context menu --------------------------------------------------------------------------------------------

void RetroBulkClassifyDialog::OnContextMenuRequested(int item, GDEPoint globalPosition)
{
    if (m_model.ItemCount() == 0)
        return;
    m_menuItem = item;
    GDEMenuModel model;
    BuildMenu("RetroBulkClassifyContext", model);
    const GDERect origin = GlobalGeometry();
    GDEPopupMenu::Open(*this, {globalPosition.x - origin.x, globalPosition.y - origin.y}, model, this, "RetroBulkClassifyContext");
}

void RetroBulkClassifyDialog::BuildMenu(std::string_view menuName, GDEMenuModel& model)
{
    (void)menuName;
    BuildMenuFor(m_menuItem, model);
}

void RetroBulkClassifyDialog::BuildMenuFor(int item, GDEMenuModel& model)
{
    model.AddCustom("View &Alternatives...", TagViewAlternatives, false, CanViewAlternatives(item));
    model.AddSeparator();
    model.AddCustom("Use &Local Image...", TagUseLocal, false, CanUseLocalImage(item));
    model.AddCustom("Use Local Image and Make &Preferred...", TagUseLocalPreferred, false, CanUseLocalImage(item));
    model.AddSeparator();
    model.AddCustom("L&ock", TagLock, false, CanLock(item));
    model.AddCustom("&Unlock", TagUnlock, false, CanUnlock(item));
}

void RetroBulkClassifyDialog::ExecuteCustomItem(std::string_view menuName, int tag)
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
    default:
        break;
    }
}

// --- errors -------------------------------------------------------------------------------------------------------

void RetroBulkClassifyDialog::ShowError(const std::string& command, const std::string& text)
{
    Log::Error() << command << ": " << text;
    m_lastError = command + ": " + text;
    m_editor.ShowStatusMessage(m_lastError);
    if (m_message != nullptr)
    {
        m_message->AppendMessage(text);
        return;
    }
    m_message = m_editor.Application().AddWindow(std::make_unique<GDEMessageDialog>(*this, command, GDEMessageIcon::Error, text));
    m_message->AddButton("Close", GDEDialogResult::Close, true);
    m_messageClosed = m_message->Closed.Connect(this, &RetroBulkClassifyDialog::OnMessageClosed);
    m_message->Open();
}

void RetroBulkClassifyDialog::OnMessageClosed(GDEDialogResult result)
{
    (void)result;
    m_message = nullptr;
}

} // namespace RetroManager
