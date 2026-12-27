#pragma once

#include <string_view>

namespace RetroManager
{

// What a row of the plan dialog's table says. The order is the order of the rows: what is removed first, then what is replaced, what is in
// the way, the problems, what is added, and the notes last.
enum class ExportPlanRowAction
{
    Remove,
    Replace,
    Conflict,
    Problem,
    Add,
    Note,
    // Never listed (only counted); here so that a row can be made for a file that is kept.
    Keep,
};

class ExportPlanRowActions
{
public:
    ExportPlanRowActions() = delete;

    [[nodiscard]] static constexpr std::string_view Name(ExportPlanRowAction action)
    {
        switch (action)
        {
        case ExportPlanRowAction::Remove:
            return "Remove";
        case ExportPlanRowAction::Replace:
            return "Replace";
        case ExportPlanRowAction::Conflict:
            return "Conflict";
        case ExportPlanRowAction::Problem:
            return "Problem";
        case ExportPlanRowAction::Add:
            return "Add";
        case ExportPlanRowAction::Note:
            return "Note";
        case ExportPlanRowAction::Keep:
            return "Keep";
        }
        return "";
    }
};

} // namespace RetroManager
