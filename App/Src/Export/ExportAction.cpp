#include "Export/ExportAction.h"

namespace RetroManager
{

std::string_view ExportActions::Name(ExportAction action)
{
    switch (action)
    {
    case ExportAction::Add:
        return "add";
    case ExportAction::Replace:
        return "replace";
    case ExportAction::Keep:
        return "keep";
    case ExportAction::Remove:
        return "remove";
    case ExportAction::Forget:
        return "forget";
    case ExportAction::Conflict:
        return "conflict";
    }
    return "keep";
}

} // namespace RetroManager
