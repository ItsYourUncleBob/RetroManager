#pragma once

#include <filesystem>

namespace GenericData
{
class GDEEditorApplication;
} // namespace GenericData

namespace RetroManager
{

// What main() does before the launcher runs: registers the application's property widgets (the description side must be in
// DDWidgetTable before the description is first built, which the launcher does) and loads the system table from the application's
// asset folder. Nothing here stops the program from starting. No instances.
class RetroStartup
{
public:
    RetroStartup() = delete;

    // The application asset folder: this relative path searched from the executable's folder upwards, else the source-tree App/Assets.
    static constexpr const char* AssetsFolderName = "App/Assets";
    // The window icon, relative to the asset folder.
    static constexpr const char* WindowIconFile = "Icons/AppIcon.svg";

    // `buildTimeAssets` is the source-tree App/Assets folder known to the build system (empty when none); it is the fallback, used only when
    // the folder is not found beside or above the executable. The asset folder is looked up
    // with the library's GDEAssetsLocator::FindApplicationAssets, exactly as the launcher looks it up for its own use. A table that
    // cannot be loaded is logged as an error and the program starts with an empty table (the system pickers then show plain text).
    static void Prepare(const std::filesystem::path& buildTimeAssets);

    // The launcher's onEditorCreated callback: installs RetroEditorExtensions (the Add Systems command, the Collection menu and the
    // RetroSystems context-menu entry) into the new editor, before a project is opened.
    static void OnEditorCreated(GenericData::GDEEditorApplication& editor);
};

} // namespace RetroManager
