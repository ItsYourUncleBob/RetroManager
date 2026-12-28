#include "Views/RetroPixelcadeReviewDialog.h"

#include <algorithm>
#include <format>

#include "Application/GDEApplication.h"
#include "Application/GDEEditorApplication.h"
#include "Data/Games/RetroGame.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "GDCommandStack.h"
#include "Layout/GDEBoxLayout.h"
#include "Log.h"
#include "Path.h"
#include "Scraper/Pixelcade/PixelcadeAccept.h"
#include "Views/RetroScrapeCommands.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDEGridView.h"
#include "Widgets/GDELabel.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

GDEThumbnailCacheOptions ThumbnailOptions()
{
    GDEThumbnailCacheOptions options;
    options.maxWidth = RetroPixelcadeReviewDialog::CellWidth * 2;
    options.maxHeight = RetroPixelcadeReviewDialog::CellWidth * 2;
    return options;
}

} // namespace

std::string RetroPixelcadeReviewDialog::EmptyText(const PixelcadeReviewReport& report)
{
    if (report.state == PixelcadeIndex::State::NotSet)
        return "The Pixelcade marquees folder is not set. Set ScraperConfig.PixelcadeMarqueesPath (select the scraper configuration in the project tree and "
               "choose the folder under Pixelcade in the property panel).";
    if (report.state == PixelcadeIndex::State::FolderMissing)
        return "The Pixelcade marquees folder does not exist or cannot be read (" + report.stateText +
               "). Set ScraperConfig.PixelcadeMarqueesPath to the folder that holds the marquee pictures.";
    if (report.slotsLooked == 0)
    {
        std::string text = "No slot of the scraper configuration asks Pixelcade for these games: no media source of a game has the source PixelcadeOnly.";
        if (report.locked != 0)
            text += std::format(" {} locked {} left out.", report.locked, report.locked == 1 ? "slot was" : "slots were");
        return text;
    }
    std::string text = std::format("Nothing to review: of {} {} looked at, {} matched confidently and {} matched nothing.", report.slotsLooked,
                                   report.slotsLooked == 1 ? "slot" : "slots", report.confident, report.noMatch);
    if (report.locked != 0)
        text += std::format(" {} locked {} left out.", report.locked, report.locked == 1 ? "slot was" : "slots were");
    return text;
}

RetroPixelcadeReviewDialog::RetroPixelcadeReviewDialog(GDEEditorApplication& editor, RetroScrapeCommands& scrape, PixelcadeReviewReport report)
    : GDEDialog(editor.MainWindow(), "Review Pixelcade Matches", {1100.0f, 760.0f}),
      m_editor(editor),
      m_scrape(scrape),
      m_document(editor.Documents().Current()),
      m_report(std::move(report)),
      m_thumbnails(editor.Application().Workers(), ThumbnailOptions()),
      m_model(m_thumbnails)
{
    m_model.SetCellWidth(CellWidth);
    m_entries = m_report.entries;
    m_total = static_cast<int>(m_entries.size());

    auto body = std::make_unique<GDEWidget>("retroPixelcadeReviewBody");
    auto bodyLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = bodyLayout.get();
    body->SetLayout(std::move(bodyLayout));

    m_count = body->AddChild(std::make_unique<GDELabel>());
    m_count->SetToolTip("How many questionable matches were found, and how many of them were accepted");
    column->AddWidget(m_count, 0.0f);

    m_state = body->AddChild(std::make_unique<GDELabel>());
    m_state->SetWordWrap(true);
    m_state->SetColorToken("@TextMuted");
    m_state->SetTextAlignment(GDEAlignment::Center);
    column->AddWidget(m_state, 1.0f);

    m_grid = body->AddChild(std::make_unique<GDEGridView>());
    m_grid->SetSelectionMode(GDESelectionMode::Single);
    m_grid->SetModel(&m_model);
    column->AddWidget(m_grid, 1.0f);

    auto* actions = body->AddChild(std::make_unique<GDEWidget>("retroPixelcadeReviewActions"));
    auto actionLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Horizontal);
    GDEBoxLayout* actionRow = actionLayout.get();
    actions->SetLayout(std::move(actionLayout));
    m_accept = actions->AddChild(std::make_unique<GDEButton>("Accept"));
    m_accept->SetToolTip("Use the candidate marquee for this game's slot and lock it (one undo step)");
    m_skip = actions->AddChild(std::make_unique<GDEButton>("Skip"));
    m_skip->SetToolTip("Leave this game's slot as it is; the row goes away until the next review");
    m_acceptAll = actions->AddChild(std::make_unique<GDEButton>("Accept All Shown"));
    m_acceptAll->SetToolTip("Accept every row of this page (one undo step)");
    m_prev = actions->AddChild(std::make_unique<GDEButton>("Prev"));
    m_pageLabel = actions->AddChild(std::make_unique<GDELabel>());
    m_pageLabel->SetTextAlignment(GDEAlignment::Center);
    m_next = actions->AddChild(std::make_unique<GDEButton>("Next"));
    actionRow->AddWidget(m_accept, 0.0f);
    actionRow->AddWidget(m_skip, 0.0f);
    actionRow->AddWidget(m_acceptAll, 0.0f);
    actionRow->AddWidget(m_prev, 0.0f);
    actionRow->AddWidget(m_pageLabel, 1.0f);
    actionRow->AddWidget(m_next, 0.0f);
    column->AddWidget(actions, 0.0f);
    SetContent(std::move(body));

    m_close = AddButton("Close", GDEDialogResult::Close, true);

    m_accept->Clicked.Connect(this, &RetroPixelcadeReviewDialog::OnAcceptClicked);
    m_skip->Clicked.Connect(this, &RetroPixelcadeReviewDialog::OnSkipClicked);
    m_acceptAll->Clicked.Connect(this, &RetroPixelcadeReviewDialog::OnAcceptAllClicked);
    m_prev->Clicked.Connect(this, &RetroPixelcadeReviewDialog::OnPrevClicked);
    m_next->Clicked.Connect(this, &RetroPixelcadeReviewDialog::OnNextClicked);
    m_close->Clicked.Connect(this, &RetroPixelcadeReviewDialog::OnCloseClicked);
    m_grid->ItemActivated.Connect(this, &RetroPixelcadeReviewDialog::OnItemActivated);
    m_grid->SelectionChanged.Connect(this, &RetroPixelcadeReviewDialog::OnSelectionChanged);
    m_editor.Documents().DocumentClosing.Connect(this, &RetroPixelcadeReviewDialog::OnDocumentClosing);

    BuildPage();
}

RetroPixelcadeReviewDialog::~RetroPixelcadeReviewDialog()
{
    m_grid->SetModel(nullptr);
}

int RetroPixelcadeReviewDialog::PageCount() const
{
    const int count = static_cast<int>(m_entries.size());
    return std::max(1, (count + PageSize - 1) / PageSize);
}

std::size_t RetroPixelcadeReviewDialog::PageEnd() const
{
    return std::min(m_entries.size(), PageFirst() + PageSize);
}

void RetroPixelcadeReviewDialog::BuildPage()
{
    m_page = std::clamp(m_page, 0, PageCount() - 1);
    std::vector<RetroPixelcadeReviewModel::Item> items;
    for (std::size_t i = PageFirst(); i < PageEnd(); ++i)
    {
        RetroPixelcadeReviewModel::Item item;
        item.entry = m_entries[i];
        if (m_document != nullptr)
            if (const auto* game = dynamic_cast<const RetroGame*>(m_document->Find(item.entry.gameId)))
                item.romName = Path::ToUtf8(Path::FromUtf8(std::string(game->RomPath())).filename());
        items.push_back(std::move(item));
    }
    m_model.SetItems(std::move(items));
    if (m_model.ItemCount() > 0)
        m_grid->SetSelectedItems({0});
    UpdateState();
}

void RetroPixelcadeReviewDialog::UpdateState()
{
    std::string count = std::format("{} questionable {}; {} accepted", m_total, m_total == 1 ? "match" : "matches", m_accepted);
    if (m_skipped != 0)
        count += std::format("; {} skipped", m_skipped);
    m_count->SetText(count);

    const bool empty = m_entries.empty();
    if (!empty)
        m_stateText.clear();
    else if (m_total == 0)
        m_stateText = EmptyText(m_report);
    else
        m_stateText = std::format("Nothing left to review: {} accepted, {} skipped.", m_accepted, m_skipped);
    m_state->SetText(m_stateText);
    m_state->SetVisible(empty);
    m_grid->SetVisible(!empty);
    m_state->InvalidateLayout();

    m_pageLabel->SetText(empty ? std::string() : std::format("Page {} of {}, {} {}", m_page + 1, PageCount(), m_entries.size(), m_entries.size() == 1 ? "match" : "matches"));
    const bool can = CanChange();
    m_accept->SetEnabled(can && SelectedItem() >= 0);
    m_skip->SetEnabled(SelectedItem() >= 0);
    m_acceptAll->SetEnabled(can && m_model.ItemCount() > 0);
    m_prev->SetEnabled(m_page > 0);
    m_next->SetEnabled(m_page + 1 < PageCount());
}

int RetroPixelcadeReviewDialog::SelectedItem() const
{
    const std::vector<int> items = m_grid->SelectedItems();
    return items.empty() ? -1 : items.front();
}

bool RetroPixelcadeReviewDialog::CanChange() const
{
    return m_document != nullptr && !m_scrape.IsBusy() && m_message == nullptr;
}

void RetroPixelcadeReviewDialog::GoToPage(int page)
{
    page = std::clamp(page, 0, PageCount() - 1);
    if (page == m_page)
        return;
    m_page = page;
    BuildPage();
}

void RetroPixelcadeReviewDialog::OnAcceptClicked()
{
    (void)Accept(SelectedItem());
}

void RetroPixelcadeReviewDialog::OnSkipClicked()
{
    (void)Skip(SelectedItem());
}

bool RetroPixelcadeReviewDialog::Accept(int item)
{
    const auto* row = m_model.ItemAt(item);
    if (row == nullptr || !CanChange())
        return false;
    const PixelcadeReviewEntry entry = row->entry;
    auto result = PixelcadeAccept::Accept(*m_document, m_editor.Stack(), entry);
    if (!result)
    {
        ShowError(std::format("{}: {}", entry.gameName, result.error().ToString()));
        return false;
    }
    const std::size_t index = PageFirst() + static_cast<std::size_t>(item);
    if (index < m_entries.size())
        m_entries.erase(m_entries.begin() + static_cast<std::ptrdiff_t>(index));
    ++m_accepted;
    const std::string text = std::format("Accept Pixelcade Marquee: {} uses {}", entry.gameName, entry.fileName);
    Log::Info() << text;
    m_editor.ShowStatusMessage(text);
    BuildPage();
    return true;
}

bool RetroPixelcadeReviewDialog::Skip(int item)
{
    if (m_model.ItemAt(item) == nullptr)
        return false;
    const std::size_t index = PageFirst() + static_cast<std::size_t>(item);
    if (index >= m_entries.size())
        return false;
    m_entries.erase(m_entries.begin() + static_cast<std::ptrdiff_t>(index));
    ++m_skipped;
    BuildPage();
    return true;
}

int RetroPixelcadeReviewDialog::AcceptAllShown()
{
    if (!CanChange() || m_model.ItemCount() == 0)
        return 0;
    const std::vector<PixelcadeReviewEntry> shown(m_entries.begin() + static_cast<std::ptrdiff_t>(PageFirst()), m_entries.begin() + static_cast<std::ptrdiff_t>(PageEnd()));
    const PixelcadeAcceptAllResult result = PixelcadeAccept::AcceptAll(*m_document, m_editor.Stack(), shown);
    std::vector<PixelcadeReviewEntry> kept;
    std::string problems;
    for (std::size_t i = 0; i < shown.size(); ++i)
    {
        if (i < result.results.size() && result.results[i])
            continue;
        kept.push_back(shown[i]);
        if (i < result.results.size())
            problems += (problems.empty() ? "" : "\n") + shown[i].gameName + ": " + result.results[i].error().ToString();
    }
    m_entries.erase(m_entries.begin() + static_cast<std::ptrdiff_t>(PageFirst()), m_entries.begin() + static_cast<std::ptrdiff_t>(PageEnd()));
    m_entries.insert(m_entries.begin() + static_cast<std::ptrdiff_t>(PageFirst()), kept.begin(), kept.end());
    m_accepted += static_cast<int>(result.accepted);
    const std::string text = std::format("Accept All Shown: {} {} accepted", result.accepted, result.accepted == 1 ? "marquee" : "marquees");
    Log::Info() << text;
    m_editor.ShowStatusMessage(text);
    BuildPage();
    if (!problems.empty())
        ShowError(std::format("{} could not be accepted and stay in the list:\n{}", kept.size(), problems));
    return static_cast<int>(result.accepted);
}

void RetroPixelcadeReviewDialog::OnDocumentClosing(GDDocument& document)
{
    if (&document != m_document)
        return;
    m_document = nullptr;
    GDEDialog::Close(GDEDialogResult::Close);
}

void RetroPixelcadeReviewDialog::ShowError(const std::string& text)
{
    Log::Error() << "Review Pixelcade Matches: " << text;
    m_lastError = text;
    m_editor.ShowStatusMessage("Review Pixelcade Matches: " + text.substr(0, text.find('\n')));
    if (m_message != nullptr)
    {
        m_message->AppendMessage(text);
        return;
    }
    m_message = m_editor.Application().AddWindow(std::make_unique<GDEMessageDialog>(m_editor.MainWindow(), "Review Pixelcade Matches", GDEMessageIcon::Error, text));
    m_message->AddButton("Close", GDEDialogResult::Close, true);
    m_messageClosed = m_message->Closed.Connect(this, &RetroPixelcadeReviewDialog::OnMessageClosed);
    m_message->Open();
}

void RetroPixelcadeReviewDialog::OnMessageClosed(GDEDialogResult result)
{
    (void)result;
    m_message = nullptr;
    UpdateState();
}

} // namespace RetroManager
