#pragma once

#include <string_view>

namespace GenericData
{
class GDEEditorApplication;
}

namespace RetroManager
{

// The small remembered numbers of the views (the Media panel's thumbnail size) in the user settings, in the "RetroManager" section that also holds
// "hideExcluded". Setting one key keeps the others. No instances.
class RetroViewSettings
{
public:
    RetroViewSettings() = delete;

    // The stored integer, or `fallback` when there is none (or it is not an integer).
    [[nodiscard]] static int GetInt(GenericData::GDEEditorApplication& editor, std::string_view key, int fallback);
    // Stores it and saves the settings file; a failure to save is logged.
    static void SetInt(GenericData::GDEEditorApplication& editor, std::string_view key, int value);
};

} // namespace RetroManager
