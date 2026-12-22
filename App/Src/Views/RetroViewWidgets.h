#pragma once

namespace RetroManager
{

// The editor side of the property widgets this application adds (the description side is RetroDescriptionWidgets). Call Register at
// the start of main(), before the launcher, and in the UI test programs. No instances.
class RetroViewWidgets
{
public:
    RetroViewWidgets() = delete;

    // Registers the "RetroSystem" row in GDEWidgetFactory. Registering twice is harmless.
    static void Register();
};

} // namespace RetroManager
