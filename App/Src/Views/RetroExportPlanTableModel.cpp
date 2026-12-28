#include "Views/RetroExportPlanTableModel.h"

#include <algorithm>

#include "Browser/BrowserFormat.h"

namespace RetroManager
{

using GenericData::GDEAlignment;
using GenericData::GDETableColumn;

RetroExportPlanTableModel::RetroExportPlanTableModel(const ExportPlanReport& report) : m_report(report)
{
    m_order.resize(report.rows.size());
    for (std::size_t i = 0; i < m_order.size(); ++i)
        m_order[i] = i;
}

namespace
{

// Orders indexes of the report's rows by one column (the size as a number).
struct SortOrder
{
    const ExportPlanReport* report;
    int column;
    bool ascending;

    bool operator()(std::size_t a, std::size_t b) const
    {
        const ExportPlanRow& x = report->rows[a];
        const ExportPlanRow& y = report->rows[b];
        int compare = 0;
        switch (column)
        {
        case RetroExportPlanTableModel::ActionColumn:
            compare = static_cast<int>(x.action) - static_cast<int>(y.action);
            break;
        case RetroExportPlanTableModel::KindColumn:
            compare = x.kind.compare(y.kind);
            break;
        case RetroExportPlanTableModel::SystemColumn:
            compare = x.system.compare(y.system);
            break;
        case RetroExportPlanTableModel::GameColumn:
            compare = x.game.compare(y.game);
            break;
        case RetroExportPlanTableModel::PathColumn:
            compare = x.path.compare(y.path);
            break;
        case RetroExportPlanTableModel::SizeColumn:
            compare = x.size < y.size ? -1 : (x.size > y.size ? 1 : 0);
            break;
        default:
            compare = x.detail.compare(y.detail);
            break;
        }
        return ascending ? compare < 0 : compare > 0;
    }
};

} // namespace

GDETableColumn RetroExportPlanTableModel::Column(int column) const
{
    switch (column)
    {
    case ActionColumn:
        return {"Action", 80.0f, true};
    case KindColumn:
        return {"Kind", 100.0f, true};
    case SystemColumn:
        return {"System", 80.0f, true};
    case GameColumn:
        return {"Game", 150.0f, true};
    case PathColumn:
        return {"Path", 250.0f, true};
    case SizeColumn:
        return {"Size", 80.0f, true, GDEAlignment::Right | GDEAlignment::VCenter};
    default:
        return {"Detail", 460.0f, true};
    }
}

std::string RetroExportPlanTableModel::CellText(int row, int column) const
{
    if (row < 0 || row >= RowCount())
        return {};
    const ExportPlanRow& item = RowAt(row);
    switch (column)
    {
    case ActionColumn:
        return std::string(ExportPlanRowActions::Name(item.action));
    case KindColumn:
        return item.kind;
    case SystemColumn:
        return item.system;
    case GameColumn:
        return item.game;
    case PathColumn:
        return item.path;
    case SizeColumn:
        return item.hasSize ? ExportRunPlan::SizeText(item.size, item.sizeEstimated) : std::string();
    case DetailColumn:
        return item.detail;
    default:
        return {};
    }
}

std::string RetroExportPlanTableModel::CellColorToken(int row, int column) const
{
    if (column != ActionColumn || row < 0 || row >= RowCount())
        return {};
    switch (RowAt(row).action)
    {
    case ExportPlanRowAction::Conflict:
    case ExportPlanRowAction::Problem:
    case ExportPlanRowAction::Remove:
        return "@Error";
    case ExportPlanRowAction::Note:
        return "@TextMuted";
    default:
        return {};
    }
}

void RetroExportPlanTableModel::RequestSort(int column, bool ascending)
{
    const SortOrder order{&m_report, column, ascending};
    std::ranges::stable_sort(m_order, order);
    Reset.Emit();
}

} // namespace RetroManager
