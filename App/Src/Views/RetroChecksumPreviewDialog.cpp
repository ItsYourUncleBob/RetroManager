#include "Views/RetroChecksumPreviewDialog.h"

#include <format>

#include "Layout/GDEBoxLayout.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDECheckBox.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDEScrollArea.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

// A row of four columns: the first widget and three texts.
std::unique_ptr<GDEWidget> MakeRow(std::unique_ptr<GDEWidget> first, const std::string& games, const std::string& toFill, const std::string& leftOut)
{
    auto row = std::make_unique<GDEWidget>("retroChecksumRow");
    auto layout = std::make_unique<GDEBoxLayout>(GDEOrientation::Horizontal);
    GDEBoxLayout* columns = layout.get();
    row->SetLayout(std::move(layout));
    columns->AddWidget(row->AddChild(std::move(first)), 2.0f);
    for (const std::string* text : {&games, &toFill, &leftOut})
        columns->AddWidget(row->AddChild(std::make_unique<GDELabel>(*text)), 1.0f);
    return row;
}

} // namespace

RetroChecksumPreviewDialog::RetroChecksumPreviewDialog(GDEWindow& parent, std::shared_ptr<const ChecksumPlan> plan)
    : GDEDialog(parent, "Write Missing Checksums to Source", {720.0f, 560.0f}), m_plan(std::move(plan))
{
    auto body = std::make_unique<GDEWidget>("retroChecksumBody");
    auto bodyLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = bodyLayout.get();
    body->SetLayout(std::move(bodyLayout));
    column->AddWidget(body->AddChild(std::make_unique<GDELabel>(std::format("Source: {}", m_plan->source.name))), 0.0f);
    column->AddWidget(body->AddChild(MakeRow(std::make_unique<GDELabel>("System"), "Games in the list", "To fill", "Left out")), 0.0f);

    auto list = std::make_unique<GDEWidget>("retroChecksumList");
    auto listLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* rows = listLayout.get();
    list->SetLayout(std::move(listLayout));
    for (const ChecksumSystem& system : m_plan->systems)
    {
        if (system.wanted.empty())
            continue;
        Row row{system.folderName, system.games, system.wanted.size(), system.LeftOutCount(), nullptr};
        auto box = std::make_unique<GDECheckBox>(row.folderName);
        box->SetChecked(true);
        row.box = box.get();
        rows->AddWidget(list->AddChild(MakeRow(std::move(box), std::to_string(row.games), std::to_string(row.toFill), std::to_string(row.leftOut))), 0.0f);
        row.box->Toggled.Connect(this, &RetroChecksumPreviewDialog::OnToggled);
        m_rows.push_back(std::move(row));
    }
    rows->AddStretch();
    auto scroll = std::make_unique<GDEScrollArea>();
    scroll->SetFitContentWidth(true);
    scroll->SetContent(std::move(list));
    column->AddWidget(body->AddChild(std::move(scroll)), 1.0f);

    m_lines.push_back(std::format("Total: {} entries to fill in {} list(s).", m_plan->ToFill(), m_plan->ListsToWrite()));
    std::string leftOut;
    for (const auto& [reason, count] : m_plan->LeftOut())
        leftOut += std::format("{}{} {}", leftOut.empty() ? "" : ", ", count, reason);
    if (!leftOut.empty())
        m_lines.push_back("Left out: " + leftOut + ".");
    constexpr std::size_t MaxProblems = 5;
    for (std::size_t i = 0; i < m_plan->problems.size() && i < MaxProblems; ++i)
        m_lines.push_back("Problem: " + m_plan->problems[i].Text());
    if (m_plan->problems.size() > MaxProblems)
        m_lines.push_back(std::format("... and {} more problem(s).", m_plan->problems.size() - MaxProblems));
    m_lines.push_back("A backup of each list is kept beside it. Undo cannot reverse this.");
    for (const std::string& text : m_lines)
        column->AddWidget(body->AddChild(std::make_unique<GDELabel>(text)), 0.0f);
    SetContent(std::move(body));

    m_write = AddButton("Write", GDEDialogResult::Ok);
    m_cancel = AddButton("Cancel", GDEDialogResult::Cancel, true);
}

std::set<std::string> RetroChecksumPreviewDialog::SelectedSystems() const
{
    std::set<std::string> selected;
    for (const Row& row : m_rows)
    {
        if (row.box->IsChecked())
            selected.insert(row.folderName);
    }
    return selected;
}

void RetroChecksumPreviewDialog::OnToggled(bool checked)
{
    (void)checked;
    m_write->SetEnabled(!SelectedSystems().empty());
}

} // namespace RetroManager
