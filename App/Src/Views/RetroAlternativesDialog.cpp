#include "Views/RetroAlternativesDialog.h"

#include <filesystem>
#include <format>

#include "Application/GDEApplication.h"
#include "Application/GDEEditorApplication.h"
#include "Application/GDEWindow.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "GDDocument.h"
#include "Layout/GDEBoxLayout.h"
#include "Log.h"
#include "Menus/GDEMenuModel.h"
#include "Menus/GDEPopupMenu.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Media/AlternativesCollector.h"
#include "Scraper/Media/AlternativesFetch.h"
#include "Scraper/Media/MediaTypeNames.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Scraper/Scrape/ScrapeProgressText.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Systems/RetroSystemTableService.h"
#include "Views/RetroAlternativesGridView.h"
#include "Views/RetroScrapeCommands.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDELabel.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

constexpr int CellWidth = 160;

GDEThumbnailCacheOptions ThumbnailOptions()
{
    GDEThumbnailCacheOptions options;
    options.maxWidth = 256;
    options.maxHeight = 256;
    return options;
}

std::string CountText(std::size_t count)
{
    return count == 0 ? "No alternatives found" : count == 1 ? "1 alternative" : std::format("{} alternatives", count);
}

} // namespace

RetroAlternativesDialog::RetroAlternativesDialog(GDEEditorApplication& editor, RetroScrapeCommands& scrape, RetroAlternativesTarget target)
    : GDEDialog(editor.MainWindow(), "Alternatives", {960.0f, 680.0f}),
      m_editor(editor),
      m_scrape(scrape),
      m_target(target),
      m_document(editor.Documents().Current()),
      m_thumbnails(editor.Application().Workers(), ThumbnailOptions()),
      m_model(m_thumbnails),
      m_run(std::make_unique<RetroAlternativesRun>(editor.Application()))
{
    m_model.SetCellWidth(CellWidth);

    auto body = std::make_unique<GDEWidget>("retroAlternativesBody");
    auto bodyLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = bodyLayout.get();
    body->SetLayout(std::move(bodyLayout));
    m_status = body->AddChild(std::make_unique<GDELabel>());
    m_status->SetToolTip("What the search for more pictures is doing, and why a source was not used");
    column->AddWidget(m_status, 0.0f);
    auto grid = std::make_unique<RetroAlternativesGridView>();
    m_grid = grid.get();
    body->AddChild(std::move(grid));
    m_grid->SetSelectionMode(GDESelectionMode::Single);
    m_grid->SetModel(&m_model);
    column->AddWidget(m_grid, 1.0f);
    SetContent(std::move(body));

    m_select = AddButton("Select", GDEDialogResult::None, true);
    m_select->SetToolTip("Use the selected picture for the slot (Return, or a double click)");
    m_preferred = AddButton("Select and Make Preferred", GDEDialogResult::None);
    m_preferred->SetToolTip("Use the selected picture and pin it, so that a later scrape chooses it again (Shift + Return, or a Shift + double click)");
    m_close = AddButton("Close", GDEDialogResult::None);
    m_select->Clicked.Connect(this, &RetroAlternativesDialog::OnSelectClicked);
    m_preferred->Clicked.Connect(this, &RetroAlternativesDialog::OnPreferredClicked);
    m_close->Clicked.Connect(this, &RetroAlternativesDialog::OnCloseClicked);

    m_grid->ItemActivated.Connect(this, &RetroAlternativesDialog::OnItemActivated);
    m_grid->SelectionChanged.Connect(this, &RetroAlternativesDialog::OnSelectionChanged);
    m_grid->ContextMenuRequested.Connect(this, &RetroAlternativesDialog::OnContextMenuRequested);
    m_run->Added.Connect(this, &RetroAlternativesDialog::OnArrived);
    m_run->Finished.Connect(this, &RetroAlternativesDialog::OnRunFinished);
    editor.Documents().DocumentClosing.Connect(this, &RetroAlternativesDialog::OnDocumentClosing);

    LoadCached();
    UpdateStatus();
    UpdateButtons();
}

RetroAlternativesDialog::~RetroAlternativesDialog()
{
    // The task stops at its next check and its result is dropped (the run's destructor); the reservation is given back with it.
    m_run.reset();
    if (m_holdsReservation)
        m_scrape.EndExternalRun();
    m_grid->SetModel(nullptr);
}

// --- what is in the cache ---------------------------------------------------------------------------------

void RetroAlternativesDialog::LoadCached()
{
    if (m_document == nullptr)
        return;
    const auto root = ScrapeServices::ResolveCacheRoot(*m_document);
    if (!root)
    {
        m_lastError = std::string(root.error().Message());
        m_note = m_lastError;
        return;
    }
    m_cacheRoot = *root;
    MediaCacheStore cache(m_cacheRoot);
    if (const auto loaded = cache.Load(); !loaded)
    {
        m_lastError = "The media cache cannot be read: " + std::string(loaded.error().Message());
        m_note = m_lastError;
        return;
    }
    const RetroSystemTable& table = RetroSystemTableService::Table();
    ScrapedSlotResolver resolver(*m_document);
    std::string title = "Alternatives";
    std::vector<AlternativeEntry> entries;
    if (m_target.kind == RetroAlternativesTarget::Kind::SystemSlot)
    {
        const auto* system = dynamic_cast<const RetroSystem*>(m_document->Find(m_target.ownerId));
        if (system == nullptr)
        {
            m_note = "The system is not in the project any more";
            return;
        }
        const ResolvedSlots resolved = resolver.ResolveSystem(*system);
        const ResolvedSlot* slot = ScrapedSlotResolver::Find(resolved, m_target.slotId);
        if (slot == nullptr)
        {
            m_note = "The slot does not apply to the system any more";
            return;
        }
        m_systemId = resolved.systemId;
        m_isSystemSlot = true;
        m_primaryType = slot->systemTypes.empty() ? -1 : static_cast<int>(slot->systemTypes.front());
        m_model.SetShowType(slot->systemTypes.size() > 1);
        title = std::format("Alternatives - {} - {}", std::string(system->Name()), slot->label);
        entries = AlternativesCollector::ForSystemSlot(cache, table, resolved, *slot);
    }
    else
    {
        const auto* game = dynamic_cast<const RetroGame*>(m_document->Find(m_target.ownerId));
        if (game == nullptr)
        {
            m_note = "The game is not in the project any more";
            return;
        }
        const ResolvedSlots resolved = resolver.ResolveGame(*game);
        m_systemId = resolved.systemId;
        if (m_target.kind == RetroAlternativesTarget::Kind::GameSlot)
        {
            const ResolvedSlot* slot = ScrapedSlotResolver::Find(resolved, m_target.slotId);
            if (slot == nullptr)
            {
                m_note = "The slot does not apply to the game any more";
                return;
            }
            m_primaryType = slot->gameTypes.empty() ? -1 : static_cast<int>(slot->gameTypes.front());
            m_model.SetShowType(slot->gameTypes.size() > 1);
            title = std::format("Alternatives - {} - {}", std::string(game->Name()), slot->label);
            entries = AlternativesCollector::ForGameSlot(cache, table, resolved, *slot);
        }
        else
        {
            const ResolvedOrphan* found = nullptr;
            for (const ResolvedOrphan& orphan : resolved.orphans)
                if (orphan.gameNode != nullptr && orphan.gameNode->Id() == m_target.nodeId)
                    found = &orphan;
            if (found == nullptr)
            {
                m_note = "The image is not in the project any more";
                return;
            }
            title = std::format("Alternatives - {} - {}", std::string(game->Name()), found->typeText);
            entries = AlternativesCollector::ForGameNode(cache, table, resolved, *found);
        }
    }
    SetTitle(title);
    m_model.SetEntries(std::move(entries));
    const int current = m_model.CurrentItem();
    if (current >= 0)
        m_grid->SetCurrentItem(current);
}

// --- the search -----------------------------------------------------------------------------------------------

void RetroAlternativesDialog::Open()
{
    GDEDialog::Open();
    StartSearch();
}

void RetroAlternativesDialog::StartSearch()
{
    if (m_document == nullptr || m_cacheRoot.empty() || m_searchStarted)
        return;
    if (m_target.kind == RetroAlternativesTarget::Kind::GameNode)
    {
        m_cachedOnly = true;
        m_note = "This image belongs to no slot, so only the pictures already in the cache are shown";
        UpdateStatus();
        return;
    }
    if (!m_scrape.BeginExternalRun())
    {
        m_cachedOnly = true;
        m_note = "A job is running, so only the pictures already in the cache are shown";
        UpdateStatus();
        return;
    }
    m_holdsReservation = true;
    const ScrapeEnvironment& environment = m_scrape.Environment();
    ScrapeServices::Options options;
    options.developerCredentials = environment.developerCredentials;
    // The local part only: the stores, the names the cache holds and the LaunchBox index. The network is asked on the worker.
    auto created = ScrapeServices::Create(*m_document, RetroSystemTableService::Table(), *environment.http, environment.loginStore.get(), *environment.clock, nullptr,
                                          options);
    std::expected<ScrapeSnapshot, Error> snapshot = std::unexpected(Error("The search was not prepared"));
    if (!created)
        snapshot = std::unexpected(created.error());
    else if (m_target.kind == RetroAlternativesTarget::Kind::SystemSlot)
    {
        const auto* system = dynamic_cast<const RetroSystem*>(m_document->Find(m_target.ownerId));
        if (system != nullptr)
            snapshot = AlternativesFetch::MakeSnapshotForSystem(*m_document, RetroSystemTableService::Table(), *system, m_target.slotId);
    }
    else
    {
        const auto* game = dynamic_cast<const RetroGame*>(m_document->Find(m_target.ownerId));
        if (game != nullptr)
            snapshot = AlternativesFetch::MakeSnapshot(*m_document, RetroSystemTableService::Table(), *game, m_target.slotId);
    }
    if (!snapshot)
    {
        m_holdsReservation = false;
        m_scrape.EndExternalRun();
        m_note = "The search could not start: " + std::string(snapshot.error().Message());
        Log::Warning() << "Alternatives: " << m_note;
        UpdateStatus();
        return;
    }
    m_searchStarted = true;
    std::shared_ptr<ScrapeServices> services(std::move(*created));
    m_run->Start(std::move(services), std::make_shared<const ScrapeSnapshot>(std::move(*snapshot)), environment.engine);
    UpdateStatus();
    UpdateButtons();
}

void RetroAlternativesDialog::OnArrived(const MediaRecord& record)
{
    ++m_arrived;
    AlternativeEntry entry;
    entry.record = record;
    entry.file = ScrapeCachePaths::ResolveStorageLocation(m_cacheRoot, m_systemId, record.storageLocation.text);
    std::error_code ec;
    if (record.isPeekedOnly || !std::filesystem::exists(entry.file, ec))
        return;
    entry.isPreferred = m_primaryType >= 0 && (m_isSystemSlot ? record.IsPreferredForSystem(m_primaryType) : record.IsPreferredFor(m_primaryType));
    entry.label = (record.isSystemMedia ? MediaTypeNames::Display(record.SystemMediaType()) : MediaTypeNames::Display(record.MediaType())) + " - " +
                  MediaTypeNames::SourceAndRegion(record.Source(), record.region.text);
    (void)m_model.Append(std::move(entry));
    UpdateStatus();
}

void RetroAlternativesDialog::OnRunFinished()
{
    if (m_holdsReservation)
    {
        m_holdsReservation = false;
        m_scrape.EndExternalRun();
    }
    m_note.clear();
    if (!m_run->HasResult())
        m_note = "The search failed: " + m_run->Error();
    else
    {
        const ScrapeRunResult& result = m_run->Result();
        std::size_t shown = 0;
        for (const std::string& note : result.notes)
        {
            Log::Info() << "Alternatives: " << note;
            if (shown++ < 2)
                m_note += (m_note.empty() ? "" : " | ") + note;
        }
    }
    UpdateStatus();
    UpdateButtons();
    if (m_closeWhenStopped || m_document == nullptr)
    {
        m_pending.reset();
        GDEDialog::Close(GDEDialogResult::Close);
        return;
    }
    if (m_pending)
    {
        const Pending pending = *m_pending;
        m_pending.reset();
        (void)Apply(pending.record, pending.makePreferred);
    }
}

void RetroAlternativesDialog::UpdateStatus()
{
    std::string text;
    if (m_run->IsRunning())
    {
        if (m_run->WasCancelled())
            text = m_pending ? "Stopping the search, then selecting..." : "Stopping the search...";
        else
        {
            text = m_arrived == 0 ? "Searching..." : std::format("Searching... ({} found so far)", m_arrived);
            const std::string screenScraper = ScrapeProgressText::ScreenScraper(m_run->Progress());
            if (!screenScraper.empty())
                text += " | " + screenScraper;
        }
    }
    else if (!m_lastError.empty() && m_model.ItemCount() == 0 && !m_searchStarted)
        text = m_lastError;
    else
    {
        text = CountText(static_cast<std::size_t>(m_model.ItemCount()));
        if (m_searchStarted && m_run->WasCancelled())
            text = "Search stopped. " + text;
        if (!m_note.empty())
            text += ". " + m_note;
    }
    m_status->SetText(text);
}

void RetroAlternativesDialog::UpdateButtons()
{
    const bool item = CurrentSelectedItem() >= 0;
    m_select->SetEnabled(item);
    m_preferred->SetEnabled(item);
}

int RetroAlternativesDialog::CurrentSelectedItem() const
{
    const std::vector<int> selected = m_grid->SelectedItems();
    return selected.empty() ? -1 : selected.front();
}

void RetroAlternativesDialog::OnSelectionChanged()
{
    UpdateButtons();
}

// --- choosing ----------------------------------------------------------------------------------------------------

void RetroAlternativesDialog::OnItemActivated(int item)
{
    (void)SelectItem(item, Has(m_grid->LastModifiers(), GDEModifiers::Shift));
}

bool RetroAlternativesDialog::SelectItem(int item, bool makePreferred)
{
    const AlternativeEntry* entry = m_model.EntryAt(item);
    if (entry == nullptr || m_document == nullptr || m_closeWhenStopped)
        return false;
    if (m_run->IsRunning())
    {
        // The search holds the cache lock until it has stopped: stop it, and apply the choice then.
        m_pending = Pending{entry->record, makePreferred};
        m_run->Cancel();
        UpdateStatus();
        return true;
    }
    return Apply(entry->record, makePreferred);
}

bool RetroAlternativesDialog::Apply(const MediaRecord& record, bool makePreferred)
{
    if (m_document == nullptr)
        return false;
    const RetroSystemTable& table = RetroSystemTableService::Table();
    GDCommandStack& stack = m_editor.Stack();
    std::expected<SelectionResult, Error> result = std::unexpected(Error("Nothing was selected"));
    if (m_target.kind == RetroAlternativesTarget::Kind::SystemSlot)
    {
        const auto* system = dynamic_cast<const RetroSystem*>(m_document->Find(m_target.ownerId));
        if (system != nullptr)
            result = MediaSelection::SelectForSystemSlot(*m_document, stack, table, *system, m_target.slotId, record, makePreferred);
    }
    else
    {
        const auto* game = dynamic_cast<const RetroGame*>(m_document->Find(m_target.ownerId));
        if (game != nullptr && m_target.kind == RetroAlternativesTarget::Kind::GameSlot)
            result = MediaSelection::SelectForGameSlot(*m_document, stack, table, *game, m_target.slotId, record, makePreferred);
        else if (game != nullptr)
        {
            auto* node = dynamic_cast<ScraperGameMedia*>(m_document->Find(m_target.nodeId));
            if (node != nullptr)
                result = MediaSelection::SelectForGameNode(*m_document, stack, table, *game, *node, record, makePreferred);
        }
    }
    if (!result)
    {
        Fail("The picture could not be selected: " + std::string(result.error().Message()));
        return false;
    }
    m_selected = *result;
    for (const std::string& note : result->notes)
        Log::Info() << "Alternatives: " << note;
    GDEDialog::Close(GDEDialogResult::Ok);
    return true;
}

void RetroAlternativesDialog::Fail(const std::string& text)
{
    Log::Error() << "Alternatives: " << text;
    m_lastError = text;
    m_status->SetText(text);
    if (m_message != nullptr)
        return;
    m_message = m_editor.Application().AddWindow(std::make_unique<GDEMessageDialog>(*this, "Alternatives", GDEMessageIcon::Error, text));
    m_message->AddButton("Close", GDEDialogResult::Close, true);
    m_messageClosed = m_message->Closed.Connect(this, &RetroAlternativesDialog::OnMessageClosed);
    m_message->Open();
}

void RetroAlternativesDialog::OnMessageClosed(GDEDialogResult result)
{
    (void)result;
    m_message = nullptr;
}

// --- closing --------------------------------------------------------------------------------------------------------

void RetroAlternativesDialog::RequestClose()
{
    if (m_run->IsRunning())
    {
        m_closeWhenStopped = true;
        m_pending.reset();
        m_run->Cancel();
        UpdateStatus();
        return;
    }
    GDEDialog::Close(GDEDialogResult::Close);
}

void RetroAlternativesDialog::Close()
{
    RequestClose();
}

void RetroAlternativesDialog::RequestCancel()
{
    RequestClose();
}

void RetroAlternativesDialog::OnDocumentClosing(GDDocument& document)
{
    if (&document != m_document)
        return;
    m_document = nullptr;
    RequestClose();
}

// --- the context menu ------------------------------------------------------------------------------------------------

void RetroAlternativesDialog::OnContextMenuRequested(int item, GDEPoint globalPosition)
{
    m_menuItem = item;
    GDEMenuModel model;
    BuildMenu("RetroAlternativesContext", model);
    const GDERect origin = GlobalGeometry();
    GDEPopupMenu::Open(*this, {globalPosition.x - origin.x, globalPosition.y - origin.y}, model, this, "RetroAlternativesContext");
}

void RetroAlternativesDialog::BuildMenu(std::string_view menuName, GDEMenuModel& model)
{
    (void)menuName;
    BuildMenuFor(m_menuItem, model);
}

void RetroAlternativesDialog::BuildMenuFor(int item, GDEMenuModel& model)
{
    const bool any = m_model.EntryAt(item) != nullptr && m_document != nullptr && !m_closeWhenStopped;
    model.AddCustom("&Select", TagSelect, false, any);
    model.AddCustom("Select and Make &Preferred", TagSelectPreferred, false, any);
}

void RetroAlternativesDialog::ExecuteCustomItem(std::string_view menuName, int tag)
{
    (void)menuName;
    ExecuteMenuFor(m_menuItem, tag);
}

void RetroAlternativesDialog::ExecuteMenuFor(int item, int tag)
{
    if (tag == TagSelect)
        (void)SelectItem(item, false);
    else if (tag == TagSelectPreferred)
        (void)SelectItem(item, true);
}

} // namespace RetroManager
