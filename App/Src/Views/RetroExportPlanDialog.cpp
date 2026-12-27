#include "Views/RetroExportPlanDialog.h"

#include <format>

#include "Layout/GDEBoxLayout.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDETableView.h"

namespace RetroManager
{

using namespace GenericData;

RetroExportPlanDialog::RetroExportPlanDialog(GDEWindow& parent, std::shared_ptr<const ExportRunPlan> plan, ExportPlanReport report)
    : GDEDialog(parent, report.title, {1280.0f, 680.0f}), m_plan(std::move(plan)), m_report(std::move(report))
{
    m_model = std::make_unique<RetroExportPlanTableModel>(m_report);

    auto body = std::make_unique<GDEWidget>("retroExportPlanBody");
    auto bodyLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = bodyLayout.get();
    body->SetLayout(std::move(bodyLayout));
    for (const std::string& text : m_report.lines)
    {
        GDELabel* line = body->AddChild(std::make_unique<GDELabel>(text));
        if (text.starts_with("WARNING") || text.starts_with("Nothing to do"))
            line->SetColorToken("@TextMuted");
        column->AddWidget(line, 0.0f);
    }
    m_problems = body->AddChild(std::make_unique<GDELabel>(m_report.ProblemsHeadline()));
    column->AddWidget(m_problems, 0.0f);
    if (!m_report.hiddenRows.empty())
    {
        m_hidden = body->AddChild(std::make_unique<GDELabel>(m_report.HiddenRowsText()));
        m_hidden->SetColorToken("@TextMuted");
        column->AddWidget(m_hidden, 0.0f);
    }
    m_table = body->AddChild(std::make_unique<GDETableView>());
    m_table->SetModel(m_model.get());
    m_table->SetSelectionMode(GDESelectionMode::Single);
    column->AddWidget(m_table, 1.0f);
    SetContent(std::move(body));

    if (m_report.nothingToDo)
    {
        m_close = AddButton("Close", GDEDialogResult::Close, true);
        return;
    }
    // Cancel is the default (Return, and Escape as always) when the plan needs a second look: removals, serious problems, not enough room.
    const bool cancelDefault = m_report.CancelIsDefault();
    m_export = AddButton("Export", GDEDialogResult::Ok, !cancelDefault);
    m_cancel = AddButton("Cancel", GDEDialogResult::Cancel, cancelDefault);
}

RetroExportPlanDialog::~RetroExportPlanDialog()
{
    // The table belongs to the dialog's widgets, which outlive this member: it stops showing the model first.
    m_table->SetModel(nullptr);
}

} // namespace RetroManager
