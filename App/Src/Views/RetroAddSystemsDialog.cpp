#include "Views/RetroAddSystemsDialog.h"

#include <format>
#include <memory>
#include <utility>

#include "Layout/GDEBoxLayout.h"
#include "Systems/RetroSystemLabels.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDECheckBox.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDEScrollArea.h"
#include "Widgets/GDESearchField.h"

namespace RetroManager
{

using namespace GenericData;

RetroAddSystemsDialog::RetroAddSystemsDialog(GDEWindow& parent, const std::vector<const RetroSystemInfo*>& systems)
    : GDEDialog(parent, "Add Systems", {460.0f, 560.0f})
{
    auto body = std::make_unique<GDEWidget>("retroAddSystemsBody");
    auto bodyLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = bodyLayout.get();
    body->SetLayout(std::move(bodyLayout));

    m_search = body->AddChild(std::make_unique<GDESearchField>());
    column->AddWidget(m_search, 0.0f);

    auto toolbar = std::make_unique<GDEWidget>("retroAddSystemsTools");
    auto toolbarLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Horizontal);
    GDEBoxLayout* toolRow = toolbarLayout.get();
    toolbar->SetLayout(std::move(toolbarLayout));
    m_all = toolbar->AddChild(std::make_unique<GDEButton>("Select All"));
    m_all->SetToolTip("Tick every system the search shows");
    m_none = toolbar->AddChild(std::make_unique<GDEButton>("Select None"));
    m_none->SetToolTip("Untick every system the search shows");
    m_count = toolbar->AddChild(std::make_unique<GDELabel>());
    m_count->SetColorToken("@TextMuted");
    toolRow->AddWidget(m_all, 0.0f);
    toolRow->AddWidget(m_none, 0.0f);
    toolRow->AddWidget(m_count, 1.0f);
    column->AddWidget(body->AddChild(std::move(toolbar)), 0.0f);

    auto list = std::make_unique<GDEWidget>("retroAddSystemsList");
    auto listLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* rows = listLayout.get();
    list->SetLayout(std::move(listLayout));
    if (systems.empty())
    {
        GDELabel* none = list->AddChild(std::make_unique<GDELabel>("Every system of the system table is already in the project."));
        none->SetColorToken("@TextMuted");
        rows->AddWidget(none, 0.0f);
    }
    bool first = true;
    RetroSystemCategory category = RetroSystemCategory::Console;
    std::size_t categoryFirst = 0;
    for (const RetroSystemInfo* info : systems)
    {
        Entry entry;
        entry.info = info;
        if (first || info->category != category)
        {
            category = info->category;
            categoryFirst = m_entries.size();
            entry.heading = list->AddChild(std::make_unique<GDELabel>(std::string(RetroSystemLabels::CategoryTitle(category))));
            entry.heading->SetColorToken("@TextMuted");
            rows->AddWidget(entry.heading, 0.0f);
        }
        first = false;
        entry.categoryFirst = categoryFirst;
        entry.box = list->AddChild(std::make_unique<GDECheckBox>(RetroSystemLabels::Label(*info)));
        entry.box->Toggled.Connect(this, &RetroAddSystemsDialog::OnToggled);
        rows->AddWidget(entry.box, 0.0f);
        m_entries.push_back(entry);
    }
    rows->AddStretch();
    auto scroll = std::make_unique<GDEScrollArea>();
    scroll->SetFitContentWidth(true);
    scroll->SetContent(std::move(list));
    column->AddWidget(body->AddChild(std::move(scroll)), 1.0f);

    SetContent(std::move(body));
    m_search->SearchChanged.Connect(this, &RetroAddSystemsDialog::OnSearchChanged);
    m_all->Clicked.Connect(this, &RetroAddSystemsDialog::OnSelectAllClicked);
    m_none->Clicked.Connect(this, &RetroAddSystemsDialog::OnSelectNoneClicked);
    m_ok = AddButton("OK", GDEDialogResult::Ok, true);
    AddButton("Cancel", GDEDialogResult::Cancel);
    RefreshCount();
}

std::vector<std::string> RetroAddSystemsDialog::SelectedIds() const
{
    std::vector<std::string> ids;
    for (const Entry& entry : m_entries)
    {
        if (entry.box->IsChecked())
            ids.push_back(entry.info->id);
    }
    return ids;
}

std::size_t RetroAddSystemsDialog::SelectedCount() const
{
    std::size_t count = 0;
    for (const Entry& entry : m_entries)
        count += entry.box->IsChecked() ? 1 : 0;
    return count;
}

std::size_t RetroAddSystemsDialog::VisibleCount() const
{
    std::size_t count = 0;
    for (const Entry& entry : m_entries)
        count += entry.box->IsVisible() ? 1 : 0;
    return count;
}

GDECheckBox* RetroAddSystemsDialog::CheckBoxFor(const std::string& id) const
{
    for (const Entry& entry : m_entries)
    {
        if (entry.info->id == id)
            return entry.box;
    }
    return nullptr;
}

void RetroAddSystemsDialog::SetSearchText(const std::string& text)
{
    m_search->SetText(text);
}

void RetroAddSystemsDialog::SetVisibleChecked(bool checked)
{
    m_bulk = true;
    for (const Entry& entry : m_entries)
    {
        if (entry.box->IsVisible())
            entry.box->SetChecked(checked);
    }
    m_bulk = false;
    RefreshCount();
}

void RetroAddSystemsDialog::OnSearchChanged(const std::string& text)
{
    // A heading shows while any system of its category does.
    std::vector<bool> categoryShown(m_entries.size(), false);
    for (std::size_t i = 0; i < m_entries.size(); ++i)
    {
        const bool shown = RetroSystemLabels::Matches(*m_entries[i].info, text);
        m_entries[i].box->SetVisible(shown);
        if (shown)
            categoryShown[m_entries[i].categoryFirst] = true;
    }
    for (std::size_t i = 0; i < m_entries.size(); ++i)
    {
        if (m_entries[i].heading != nullptr)
            m_entries[i].heading->SetVisible(categoryShown[i]);
    }
    RefreshCount();
}

void RetroAddSystemsDialog::OnToggled(bool checked)
{
    (void)checked;
    if (!m_bulk)
        RefreshCount();
}

void RetroAddSystemsDialog::OnSelectAllClicked()
{
    SetVisibleChecked(true);
}

void RetroAddSystemsDialog::OnSelectNoneClicked()
{
    SetVisibleChecked(false);
}

void RetroAddSystemsDialog::RefreshCount()
{
    const std::size_t selected = SelectedCount();
    m_count->SetText(std::format("{} selected, {} shown", selected, VisibleCount()));
    m_ok->SetEnabled(selected > 0);
}

} // namespace RetroManager
