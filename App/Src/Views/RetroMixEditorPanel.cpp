#include "Views/RetroMixEditorPanel.h"

#include <algorithm>
#include <cmath>
#include <format>

#include "Application/GDEApplication.h"
#include "Application/GDEEditorApplication.h"
#include "Application/GDEWindow.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Mix/MixImage.h"
#include "Data/Mix/MixImageFallback.h"
#include "Data/Mix/MixLayer.h"
#include "Data/Scraper/ScraperGame.h"
#include "Documents/GDEDocumentManager.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDSelection.h"
#include "Imaging/MixCompositor.h"
#include "Imaging/MixEditTarget.h"
#include "Imaging/MixPlanBuilder.h"
#include "Layout/GDEBoxLayout.h"
#include "Log.h"
#include "Views/RetroGamePickerDialog.h"
#include "Views/RetroScrapeCommands.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDECheckBox.h"
#include "Widgets/GDEDropdown.h"
#include "Widgets/GDELabel.h"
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

GDECanvasItem ToCanvasItem(const MixCanvasItem& item)
{
    GDECanvasItem out;
    out.id = item.id;
    out.x = item.x;
    out.y = item.y;
    out.width = item.width;
    out.height = item.height;
    out.rotation = item.rotation;
    out.pivotX = item.pivotX;
    out.pivotY = item.pivotY;
    out.selectable = item.selectable;
    out.movable = item.movable;
    out.resizable = item.resizable;
    out.rotatable = item.rotatable;
    return out;
}

MixDragBox ToBox(const GDECanvasItem& item)
{
    return {item.x, item.y, item.width, item.height, item.rotation};
}

std::string Join(const std::vector<std::string>& parts, std::string_view separator)
{
    std::string text;
    for (const std::string& part : parts)
    {
        if (!text.empty())
            text += separator;
        text += part;
    }
    return text;
}

GDEWidget* MakeRow(GDEWidget& parent, const char* name, GDEBoxLayout*& layout)
{
    auto* row = parent.AddChild(std::make_unique<GDEWidget>(name));
    auto rowLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Horizontal);
    layout = rowLayout.get();
    row->SetLayout(std::move(rowLayout));
    return row;
}

} // namespace

RetroMixEditorPanel::RetroMixEditorPanel(GDEEditorApplication& editor, RetroScrapeCommands& scrape)
    : GDEWidget("retroMixPanel"), m_editor(editor), m_scrape(scrape), m_defer(editor.Application().MainQueue()), m_run(editor.Application())
{
    auto columnLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = columnLayout.get();
    column->SetMargins(GDEInsets{GDEWidgetSupport::Metric("viewInset"), 0.0f, GDEWidgetSupport::Metric("viewInset"), GDEWidgetSupport::Metric("viewInset")});
    column->SetSpacing(0.0f);
    SetLayout(std::move(columnLayout));

    // First row: what is shown, the level, the view buttons.
    GDEBoxLayout* row = nullptr;
    m_toolbar = MakeRow(*this, "retroMixToolbar", row);
    m_header = m_toolbar->AddChild(std::make_unique<GDELabel>());
    m_header->SetToolTip("The mix the panel shows: the last mix or fallback you selected under Mixes");
    m_levels = m_toolbar->AddChild(std::make_unique<GDEDropdown>());
    m_levels->SetToolTip("The layout shown: the mix itself or one of its fallbacks (choosing one selects it in the project tree)");
    m_fit = m_toolbar->AddChild(std::make_unique<GDEButton>("Fit"));
    m_fit->SetToolTip("Zoom so that the whole canvas fits");
    m_centre = m_toolbar->AddChild(std::make_unique<GDEButton>("Centre"));
    m_centre->SetToolTip("Centre the canvas, keeping the zoom");
    m_actual = m_toolbar->AddChild(std::make_unique<GDEButton>("1:1"));
    m_actual->SetToolTip("Show the picture at its real size");
    m_zoom = m_toolbar->AddChild(std::make_unique<GDELabel>("100%"));
    row->AddWidget(m_header, 2.0f);
    row->AddWidget(m_levels, 2.0f);
    row->AddWidget(m_fit, 0.0f);
    row->AddWidget(m_centre, 0.0f);
    row->AddWidget(m_actual, 0.0f);
    row->AddWidget(m_zoom, 0.0f);
    column->AddWidget(m_toolbar, 0.0f);

    // Second row: the preview game.
    m_gameBar = MakeRow(*this, "retroMixGameBar", row);
    auto* previewCaption = m_gameBar->AddChild(std::make_unique<GDELabel>("Preview:"));
    m_systems = m_gameBar->AddChild(std::make_unique<GDEDropdown>());
    m_systems->SetToolTip("The system whose scraped games are previewed");
    m_gameButton = m_gameBar->AddChild(std::make_unique<GDEButton>("(no game)"));
    m_gameButton->SetToolTip("Choose the preview game from a list with a filter");
    m_previous = m_gameBar->AddChild(std::make_unique<GDEButton>("Previous"));
    m_previous->SetToolTip("The game before this one in the system");
    m_next = m_gameBar->AddChild(std::make_unique<GDEButton>("Next"));
    m_next->SetToolTip("The game after this one in the system");
    m_follow = m_gameBar->AddChild(std::make_unique<GDECheckBox>("Follow selection"));
    m_follow->SetToolTip("A game selected in the project tree becomes the preview game");
    m_follow->SetChecked(true);
    row->AddWidget(previewCaption, 0.0f);
    row->AddWidget(m_systems, 2.0f);
    row->AddWidget(m_gameButton, 3.0f);
    row->AddWidget(m_previous, 0.0f);
    row->AddWidget(m_next, 0.0f);
    row->AddWidget(m_follow, 0.0f);
    column->AddWidget(m_gameBar, 0.0f);

    m_canvas = AddChild(std::make_unique<GDECanvasView>());
    column->AddWidget(m_canvas, 1.0f);
    m_status = AddChild(std::make_unique<GDELabel>());
    m_status->SetWordWrap(true);
    m_status->SetColorToken("@TextMuted");
    column->AddWidget(m_status, 0.0f);
    m_placeholder = AddChild(std::make_unique<GDELabel>());
    m_placeholder->SetWordWrap(true);
    m_placeholder->SetColorToken("@TextMuted");
    m_placeholder->SetTextAlignment(GDEAlignment::Center);
    column->AddWidget(m_placeholder, 1.0f);

    m_levels->CurrentIndexChanged.Connect(this, &RetroMixEditorPanel::OnLevelPicked);
    m_systems->CurrentIndexChanged.Connect(this, &RetroMixEditorPanel::OnSystemPicked);
    m_fit->Clicked.Connect(this, &RetroMixEditorPanel::OnFitClicked);
    m_centre->Clicked.Connect(this, &RetroMixEditorPanel::OnCentreClicked);
    m_actual->Clicked.Connect(this, &RetroMixEditorPanel::OnActualClicked);
    m_gameButton->Clicked.Connect(this, &RetroMixEditorPanel::OnGameClicked);
    m_previous->Clicked.Connect(this, &RetroMixEditorPanel::OnPreviousClicked);
    m_next->Clicked.Connect(this, &RetroMixEditorPanel::OnNextClicked);
    m_follow->Toggled.Connect(this, &RetroMixEditorPanel::OnFollowToggled);
    m_canvas->SelectionChanged.Connect(this, &RetroMixEditorPanel::OnCanvasSelection);
    m_canvas->ItemDragBegan.Connect(this, &RetroMixEditorPanel::OnDragBegan);
    m_canvas->ItemDragEnded.Connect(this, &RetroMixEditorPanel::OnDragEnded);
    m_canvas->ItemNudged.Connect(this, &RetroMixEditorPanel::OnNudged);
    m_canvas->ViewChanged.Connect(this, &RetroMixEditorPanel::OnViewChanged);
    m_defer.Fired.Connect(this, &RetroMixEditorPanel::OnDeferred);
    m_run.Composed.Connect(this, &RetroMixEditorPanel::OnComposed);
    m_run.Failed.Connect(this, &RetroMixEditorPanel::OnComposeFailed);
    m_editor.Selection().Changed.Connect(this, &RetroMixEditorPanel::OnEditorSelectionChanged);
    m_editor.Stack().Changed.Connect(this, &RetroMixEditorPanel::OnStackChanged);
    m_editor.Documents().DocumentOpened.Connect(this, &RetroMixEditorPanel::OnDocumentOpened);
    m_editor.Documents().DocumentClosing.Connect(this, &RetroMixEditorPanel::OnDocumentClosing);
    m_scrape.CacheChanged.Connect(this, &RetroMixEditorPanel::OnCacheChanged);

    ShowPlaceholder("Select a mix under Mixes to edit it");
    OnEditorSelectionChanged();
}

RetroMixEditorPanel::~RetroMixEditorPanel() = default;

bool RetroMixEditorPanel::FollowsSelection() const
{
    return m_follow->IsChecked();
}

// --- showing and hiding ------------------------------------------------------------------------------------

void RetroMixEditorPanel::ShowPlaceholder(const std::string& text)
{
    m_placeholder->SetText(text);
    m_placeholder->SetVisible(true);
    m_toolbar->SetVisible(false);
    m_gameBar->SetVisible(false);
    m_canvas->SetVisible(false);
    m_status->SetVisible(false);
    m_header->SetText("(no mix)");
    InvalidateLayout();
}

void RetroMixEditorPanel::ShowEditor()
{
    if (!m_placeholder->IsVisible())
        return;
    m_placeholder->SetVisible(false);
    m_toolbar->SetVisible(true);
    m_gameBar->SetVisible(true);
    m_canvas->SetVisible(true);
    m_status->SetVisible(true);
    InvalidateLayout();
}

// --- following the project ----------------------------------------------------------------------------------

void RetroMixEditorPanel::OnEditorSelectionChanged()
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr || m_pushing || m_editor.Selection().Objects().empty())
        return;

    // A game selected in the tree is the preview game while "Follow selection" is on.
    bool changed = false;
    if (m_follow->IsChecked())
    {
        for (const GDObject* object : m_editor.Selection().Objects())
        {
            UniqueId game;
            for (const GDObject* node = object; node != nullptr && game.IsNull(); node = node->Owner())
            {
                if (const auto* retro = dynamic_cast<const RetroGame*>(node))
                    game = retro->Id();
                else if (const auto* scraped = dynamic_cast<const ScraperGame*>(node))
                    game = scraped->GameRef().id;
            }
            if (!game.IsNull() && document->Find(game) != nullptr)
            {
                if (game != m_gameId)
                {
                    m_gameId = game;
                    m_systemId = MixPreviewGames::SystemOf(*document, game);
                    changed = true;
                }
                break;
            }
        }
    }

    for (const GDObject* object : m_editor.Selection().Objects())
    {
        const MixEditTarget target = MixEditTarget::Of(*document, *object);
        if (!target.IsValid())
            continue;
        const bool otherLevel = target.mixId != m_mixId || target.levelId != m_levelId;
        if (otherLevel)
        {
            m_mixId = target.mixId;
            m_levelId = target.levelId;
            m_fitNext = true;
            changed = true;
        }
        if (target.layerId != m_layerId || otherLevel)
        {
            m_layerId = target.layerId;
            const FlagScope syncing(m_syncing);
            m_canvas->SetSelectedItem(m_layerId.IsNull() ? std::nullopt : std::optional<std::uint64_t>(m_layerId.Bits()));
            if (!otherLevel)
                UpdateStatus();
        }
        break;
    }
    if (changed)
        RequestRecompose();
}

void RetroMixEditorPanel::OnStackChanged()
{
    if (!m_mixId.IsNull())
        RequestRecompose();
}

void RetroMixEditorPanel::OnCacheChanged()
{
    if (!m_mixId.IsNull())
        RequestRecompose();
}

void RetroMixEditorPanel::OnDocumentOpened(GDDocument& document)
{
    (void)document;
    m_mixId = UniqueId();
    m_levelId = UniqueId();
    m_layerId = UniqueId();
    m_gameId = UniqueId();
    m_systemId = UniqueId();
    ShowPlaceholder("Select a mix under Mixes to edit it");
    OnEditorSelectionChanged();
}

void RetroMixEditorPanel::OnDocumentClosing(GDDocument& document)
{
    (void)document;
    // Nothing may refer to the project that is going away: a running composition is dropped.
    m_run.Cancel();
    m_defer.Cancel();
    m_mixId = UniqueId();
    m_levelId = UniqueId();
    m_layerId = UniqueId();
    m_gameId = UniqueId();
    m_systemId = UniqueId();
    m_levelIds.clear();
    m_systemList.clear();
    m_itemSet = MixCanvasItemSet();
    m_result = MixComposeResult();
    m_canvas->SetItems({});
    m_canvas->SetImage(nullptr);
    m_canvas->SetCanvasSize(0, 0);
    ShowPlaceholder("No project is open.");
}

void RetroMixEditorPanel::OnDeferred()
{
    Recompose();
}

// --- the preview game ----------------------------------------------------------------------------------------

bool RetroMixEditorPanel::SetPreviewGame(const UniqueId& gameId)
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr || dynamic_cast<const RetroGame*>(document->Find(gameId)) == nullptr)
        return false;
    m_gameId = gameId;
    m_systemId = MixPreviewGames::SystemOf(*document, gameId);
    RequestRecompose();
    return true;
}

bool RetroMixEditorPanel::StepGame(bool next)
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr)
        return false;
    const UniqueId target = MixPreviewGames::Neighbour(MixPreviewGames::GamesOf(*document, m_systemId), m_gameId, next);
    return !target.IsNull() && SetPreviewGame(target);
}

bool RetroMixEditorPanel::ChooseGame()
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr || m_picker != nullptr)
        return false;
    std::vector<MixPreviewGame> games = MixPreviewGames::GamesOf(*document, m_systemId);
    if (games.empty())
        return false;
    m_picker = m_editor.Application().AddWindow(std::make_unique<RetroGamePickerDialog>(m_editor.MainWindow(), "Choose Preview Game", std::move(games), m_gameId));
    m_pickerClosed = m_picker->Closed.Connect(this, &RetroMixEditorPanel::OnPickerClosed);
    m_picker->Open();
    return true;
}

void RetroMixEditorPanel::OnPickerClosed(GDEDialogResult result)
{
    RetroGamePickerDialog* dialog = m_picker;
    m_picker = nullptr;
    if (result == GDEDialogResult::Ok && dialog != nullptr && !dialog->SelectedGame().IsNull())
        (void)SetPreviewGame(dialog->SelectedGame());
}

void RetroMixEditorPanel::SetFollowSelection(bool follow)
{
    m_follow->SetChecked(follow);
}

void RetroMixEditorPanel::OnFollowToggled(bool follow)
{
    if (follow)
        OnEditorSelectionChanged();
}

void RetroMixEditorPanel::OnSystemPicked(int index)
{
    GDDocument* document = m_editor.Documents().Current();
    if (m_syncing || document == nullptr || index < 0 || index >= static_cast<int>(m_systemList.size()))
        return;
    const UniqueId system = m_systemList[static_cast<std::size_t>(index)].systemId;
    if (system == m_systemId)
        return;
    const std::vector<MixPreviewGame> games = MixPreviewGames::GamesOf(*document, system);
    if (!games.empty())
        (void)SetPreviewGame(games.front().gameId);
}

// --- what is shown ---------------------------------------------------------------------------------------------

bool RetroMixEditorPanel::ShowLevel(const UniqueId& levelId)
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr || std::ranges::find(m_levelIds, levelId) == m_levelIds.end())
        return false;
    GDObject* level = document->Find(levelId);
    if (level == nullptr)
        return false;
    m_editor.Selection().Set({level});
    return true;
}

void RetroMixEditorPanel::OnLevelPicked(int index)
{
    if (m_syncing || index < 0 || index >= static_cast<int>(m_levelIds.size()))
        return;
    (void)ShowLevel(m_levelIds[static_cast<std::size_t>(index)]);
}

bool RetroMixEditorPanel::ShowMix(const UniqueId& mixId, const UniqueId& gameId)
{
    GDDocument* document = m_editor.Documents().Current();
    GDObject* mix = document != nullptr ? document->Find(mixId) : nullptr;
    if (dynamic_cast<MixImage*>(mix) == nullptr)
        return false;
    if (!gameId.IsNull() && !SetPreviewGame(gameId))
        return false;
    m_editor.Selection().Set({mix});
    m_editor.ShowPanel(PanelId, false);
    return true;
}

bool RetroMixEditorPanel::SelectLayer(const UniqueId& layerId)
{
    GDDocument* document = m_editor.Documents().Current();
    GDObject* layer = document != nullptr ? document->Find(layerId) : nullptr;
    if (dynamic_cast<MixLayer*>(layer) == nullptr)
        return false;
    {
        const FlagScope pushing(m_pushing);
        m_editor.Selection().Set({layer});
    }
    m_layerId = layerId;
    const FlagScope syncing(m_syncing);
    m_canvas->SetSelectedItem(layerId.Bits());
    UpdateStatus();
    return true;
}

void RetroMixEditorPanel::RebuildLevelPicker(const MixImage& mix)
{
    std::vector<UniqueId> ids{mix.Id()};
    std::vector<std::string> names{std::string(mix.Name())};
    for (const auto& child : mix.Children())
        if (const auto* fallback = dynamic_cast<const MixImageFallback*>(child.get()))
        {
            ids.push_back(fallback->Id());
            names.push_back(std::string(fallback->Name()) + " (fallback)");
        }
    if (std::ranges::find(ids, m_levelId) == ids.end())
        m_levelId = mix.Id();
    bool same = ids == m_levelIds && m_levels->ItemCount() == static_cast<int>(names.size());
    for (int i = 0; same && i < m_levels->ItemCount(); ++i)
        same = m_levels->ItemText(i) == names[static_cast<std::size_t>(i)];
    const FlagScope syncing(m_syncing);
    if (!same)
    {
        m_levelIds = ids;
        m_levels->SetItems(names);
    }
    const auto at = std::ranges::find(m_levelIds, m_levelId);
    m_levels->SetCurrentIndex(static_cast<int>(at - m_levelIds.begin()));
}

void RetroMixEditorPanel::RebuildSystemPicker(GDDocument& document)
{
    std::vector<MixPreviewSystem> systems = MixPreviewGames::Systems(document);
    bool same = systems.size() == m_systemList.size();
    for (std::size_t i = 0; same && i < systems.size(); ++i)
        same = systems[i].systemId == m_systemList[i].systemId && systems[i].games == m_systemList[i].games && systems[i].name == m_systemList[i].name;
    const FlagScope syncing(m_syncing);
    if (!same)
    {
        m_systemList = std::move(systems);
        std::vector<std::string> names;
        for (const MixPreviewSystem& system : m_systemList)
            names.push_back(std::format("{} ({}, {} games)", system.name, system.tableId, system.games));
        m_systems->SetItems(names);
    }
    int index = -1;
    for (std::size_t i = 0; i < m_systemList.size(); ++i)
        if (m_systemList[i].systemId == m_systemId)
            index = static_cast<int>(i);
    m_systems->SetPlaceholder(m_systemList.empty() ? "(no scraped games)" : "(system)");
    m_systems->SetCurrentIndex(index);
}

void RetroMixEditorPanel::UpdateGameControls(GDDocument& document)
{
    const auto* game = dynamic_cast<const RetroGame*>(document.Find(m_gameId));
    m_gameButton->SetText(game != nullptr ? std::string(game->Name()) : std::string("(no game)"));
    const std::vector<MixPreviewGame> games = MixPreviewGames::GamesOf(document, m_systemId);
    m_gameButton->SetEnabled(!games.empty());
    m_previous->SetEnabled(!MixPreviewGames::Neighbour(games, m_gameId, false).IsNull());
    m_next->SetEnabled(!MixPreviewGames::Neighbour(games, m_gameId, true).IsNull());
}

void RetroMixEditorPanel::Recompose()
{
    m_defer.Cancel();
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr)
    {
        m_run.Cancel();
        ShowPlaceholder("No project is open.");
        return;
    }
    const auto* mix = m_mixId.IsNull() ? nullptr : dynamic_cast<const MixImage*>(document->Find(m_mixId));
    if (mix == nullptr)
    {
        m_run.Cancel();
        m_mixId = UniqueId();
        m_levelId = UniqueId();
        m_layerId = UniqueId();
        m_itemSet = MixCanvasItemSet();
        m_canvas->SetItems({});
        m_canvas->SetImage(nullptr);
        ShowPlaceholder("Select a mix under Mixes to edit it");
        return;
    }
    ShowEditor();
    RebuildLevelPicker(*mix);

    MixPlanBuilder builder(*document);
    if (m_gameId.IsNull() || dynamic_cast<const RetroGame*>(document->Find(m_gameId)) == nullptr)
    {
        m_gameId = MixPreviewGames::InitialGame(*document, builder, *mix);
        m_systemId = MixPreviewGames::SystemOf(*document, m_gameId);
    }
    RebuildSystemPicker(*document);
    UpdateGameControls(*document);
    const auto* game = dynamic_cast<const RetroGame*>(document->Find(m_gameId));

    MixPlan plan = builder.Build(*mix, game);
    int shown = 0;
    for (std::size_t i = 0; i < plan.levels.size(); ++i)
        if (plan.levels[i].id == m_levelId)
            shown = static_cast<int>(i);
    if (plan.levels.empty())
    {
        ShowPlaceholder("The mix has no layout.");
        return;
    }
    m_shownPlan = plan.levels[static_cast<std::size_t>(shown)];
    m_appliedLevel = plan.activeLevel;
    m_planNotes = plan.warnings;
    m_composeError.clear();

    // Which level applies to the preview game.
    const std::string gameName = game != nullptr ? std::string(game->Name()) : std::string();
    if (game == nullptr)
        m_appliedText = "No scraped game: only system and static pictures can show. A preview of the game's own media needs a scraped game.";
    else if (plan.HasActiveLevel())
        m_appliedText = plan.activeLevel == 0 ? std::format("For {}: {} applies", gameName, plan.levels[0].name)
                                               : std::format("For {}: the fallback {} applies", gameName, plan.Active()->name);
    else
        m_appliedText = std::format("For {}: no layout is complete: missing {}", gameName, Join(plan.levels[0].missing, ", "));

    std::string header = std::format("Mix: {}", plan.mixName);
    if (shown > 0)
        header += std::format(" > {}", m_shownPlan.name);
    m_header->SetText(header);

    const int width = m_shownPlan.canvasWidth;
    const int height = m_shownPlan.canvasHeight;
    if (width < 1 || height < 1)
    {
        m_run.Cancel();
        m_composeError = std::format("The canvas size of {} is {} x {}: it must be at least 1 x 1", m_shownPlan.name, width, height);
        m_canvas->SetItems({});
        m_canvas->SetImage(nullptr);
        m_canvas->SetCanvasSize(0, 0);
        m_itemSet = MixCanvasItemSet();
        UpdateStatus();
        return;
    }
    const bool resized = m_canvas->CanvasWidth() != width || m_canvas->CanvasHeight() != height;
    m_canvas->SetCanvasSize(width, height);
    if (m_fitNext || resized)
    {
        m_canvas->ZoomToFit();
        m_fitNext = false;
    }
    MixComposeOptions options;
    options.skipMissing = true;
    m_requested = m_run.Request(std::move(plan), shown, options);
    UpdateStatus();
}

void RetroMixEditorPanel::OnComposed(std::uint64_t number, const MixComposeResult& result)
{
    (void)number;
    // The project changed after this picture was planned (a recomposition is waiting): it is out of date, and its outlines would put an outline that is
    // being edited back where it was.
    if (m_defer.IsPending())
        return;
    m_result = result;
    m_composeError.clear();
    m_itemSet = MixCanvasItems::Build(m_shownPlan, m_result);
    m_canvas->SetImage(m_result.image);
    ++m_composedCount;
    PushItems();
    UpdateStatus();
}

void RetroMixEditorPanel::OnComposeFailed(std::uint64_t number, const std::string& text)
{
    (void)number;
    if (m_defer.IsPending())
        return;
    m_composeError = text;
    m_result = MixComposeResult();
    m_itemSet = MixCanvasItemSet();
    m_canvas->SetImage(nullptr);
    m_canvas->SetItems({});
    ++m_composedCount;
    UpdateStatus();
}

void RetroMixEditorPanel::PushItems()
{
    std::vector<GDECanvasItem> items;
    items.reserve(m_itemSet.items.size());
    for (const MixCanvasItem& item : m_itemSet.items)
        items.push_back(ToCanvasItem(item));
    const FlagScope syncing(m_syncing);
    m_canvas->SetItems(std::move(items));
    m_canvas->SetSelectedItem(m_layerId.IsNull() ? std::nullopt : std::optional<std::uint64_t>(m_layerId.Bits()));
}

void RetroMixEditorPanel::UpdateStatus()
{
    std::vector<std::string> lines;
    if (!m_appliedText.empty())
        lines.push_back(m_appliedText);
    if (!m_shownPlan.complete && !m_shownPlan.missing.empty())
        lines.push_back(std::format("{} lacks for this game: {}; the layers that are missing are not drawn", m_shownPlan.name, Join(m_shownPlan.missing, "; ")));
    if (!m_composeError.empty())
        lines.push_back("Cannot be composed: " + m_composeError);
    for (const std::string& warning : m_planNotes)
        lines.push_back("Warning: " + warning);
    for (const std::string& warning : m_result.warnings)
        lines.push_back("Warning: " + warning);
    if (!m_itemSet.empty.empty())
        lines.push_back("Nothing to show (a layer of natural size without a picture has no box): " + Join(m_itemSet.empty, ", "));
    if (!m_layerId.IsNull())
    {
        if (const MixLayerGeometry* geometry = m_itemSet.GeometryOf(m_layerId.Bits()))
        {
            if (geometry->hidden)
                lines.push_back(geometry->name + " is hidden: its outline is shown so that it can be found, but it cannot be dragged");
            else if (!geometry->editable)
                lines.push_back(geometry->name + ": " + geometry->reason + ", so it cannot be dragged here (change its Transform in the property panel)");
        }
    }
    m_status->SetText(Join(lines, "\n"));
    OnViewChanged();
}

// --- the canvas ---------------------------------------------------------------------------------------------------

void RetroMixEditorPanel::OnCanvasSelection(std::optional<std::uint64_t> id)
{
    if (m_syncing)
        return;
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr)
        return;
    if (id.has_value())
    {
        (void)SelectLayer(UniqueId(*id));
        return;
    }
    // Empty space: the layer is deselected; the level is selected in the tree.
    m_layerId = UniqueId();
    if (GDObject* level = document->Find(m_levelId))
    {
        const FlagScope pushing(m_pushing);
        m_editor.Selection().Set({level});
    }
    UpdateStatus();
}

void RetroMixEditorPanel::OnDragBegan(std::uint64_t id)
{
    m_dragId = id;
    if (const GDECanvasItem* item = m_canvas->FindItem(id))
        m_dragStart = *item;
}

const MixCanvasItemSet* RetroMixEditorPanel::ItemsForEdit(std::uint64_t id) const
{
    return m_itemSet.GeometryOf(id) != nullptr ? &m_itemSet : nullptr;
}

void RetroMixEditorPanel::OnDragEnded(std::uint64_t id, GDECanvasItem item, bool cancelled)
{
    const bool known = id == m_dragId;
    m_dragId = 0;
    GDDocument* document = m_editor.Documents().Current();
    auto* layer = document != nullptr ? dynamic_cast<MixLayer*>(document->Find(UniqueId(id))) : nullptr;
    if (cancelled || !known || layer == nullptr || ItemsForEdit(id) == nullptr)
    {
        PushItems();
        return;
    }
    // The values as they are in the model now (an earlier edit may not have been recomposed yet).
    MixLayerGeometry geometry = *m_itemSet.GeometryOf(id);
    geometry.values = MixPlanBuilder::LayoutOf(*layer);
    const MixEditResult edit = MixEdit::FromDrag(geometry, ToBox(m_dragStart), ToBox(item));
    if (!edit.Changes())
    {
        PushItems();
        return;
    }
    ApplyEdit(id, edit);
}

void RetroMixEditorPanel::OnNudged(std::uint64_t id, double dx, double dy)
{
    GDDocument* document = m_editor.Documents().Current();
    auto* layer = document != nullptr ? dynamic_cast<MixLayer*>(document->Find(UniqueId(id))) : nullptr;
    const GDECanvasItem* live = m_canvas->FindItem(id);
    if (layer == nullptr || live == nullptr || ItemsForEdit(id) == nullptr)
    {
        PushItems();
        return;
    }
    MixLayerGeometry geometry = *m_itemSet.GeometryOf(id);
    geometry.values = MixPlanBuilder::LayoutOf(*layer);
    MixDragBox after = ToBox(*live);
    MixDragBox before = after;
    before.x -= dx;
    before.y -= dy;
    const MixEditResult edit = MixEdit::FromNudge(geometry, before, dx, dy);
    if (!edit.Changes())
    {
        PushItems();
        return;
    }
    ApplyEdit(id, edit);
}

void RetroMixEditorPanel::ApplyEdit(std::uint64_t id, const MixEditResult& edit)
{
    GDDocument* document = m_editor.Documents().Current();
    auto* layer = document != nullptr ? dynamic_cast<MixLayer*>(document->Find(UniqueId(id))) : nullptr;
    if (layer == nullptr)
        return;
    std::string problem;
    if (!MixEdit::Apply(m_editor.Stack(), *layer, edit, problem))
    {
        Log::Error() << edit.UndoText() << ": " << problem;
        m_editor.ShowStatusMessage(edit.UndoText() + ": " + problem);
        PushItems();
        return;
    }
    // The stack's Changed asked for a recomposition; the outline shows the dropped box until it arrives.
    RequestRecompose();
}

void RetroMixEditorPanel::OnViewChanged()
{
    m_zoom->SetText(std::format("{}%", static_cast<int>(std::lround(m_canvas->Zoom() * 100.0))));
}

void RetroMixEditorPanel::OnFitClicked()
{
    m_canvas->ZoomToFit();
}

void RetroMixEditorPanel::OnCentreClicked()
{
    m_canvas->Centre();
}

void RetroMixEditorPanel::OnActualClicked()
{
    m_canvas->ZoomActualSize();
}

} // namespace RetroManager
