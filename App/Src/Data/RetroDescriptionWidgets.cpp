#include "Data/RetroDescriptionWidgets.h"

#include <expected>
#include <string>

#include "DDWidgetTable.h"
#include "Log.h"

namespace RetroManager
{

bool RetroDescriptionWidgets::Register()
{
    const std::expected<void, GenericData::Error> registered = GenericData::DDWidgetTable::Register(std::string(SystemPicker), {});
    if (!registered)
    {
        GenericData::Log::Error() << registered.error();
        return false;
    }
    return true;
}

} // namespace RetroManager
