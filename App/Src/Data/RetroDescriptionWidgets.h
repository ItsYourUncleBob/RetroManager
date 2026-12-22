#pragma once

#include <string_view>

namespace RetroManager
{

// The description side of the property widgets this application adds: the names the GD_ATTR_WIDGET attributes use must be in the
// library's widget table before the description is first built (GDDescription::Instance), so Register is called at the start of
// main(), before the launcher, and by the test programs. The editor side (the rows) is in Views/RetroViewWidgets. UI-free. No instances.
class RetroDescriptionWidgets
{
public:
    RetroDescriptionWidgets() = delete;

    // The system picker: a string property holding a system-table id (or a list of them).
    static constexpr std::string_view SystemPicker = "RetroSystem";

    // Registers the widgets in DDWidgetTable; false (and an error logged) when the table refuses one. Registering twice is harmless.
    static bool Register();
};

} // namespace RetroManager
