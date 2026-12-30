// RetroManager: a manager for games and game media. Everything about starting an editor (command line, console, log level,
// window, project, loop, last-resort exception handler) is the library's GDEEditorLauncher; the data classes of the
// application (RetroManagerCore) register themselves when the program starts.

#include "Application/GDEEditorLauncher.h"
#include "RetroManager/RetroStartup.h"

using namespace GenericData;

int main(int argc, char** argv)
{
    // Widgets and the system table first: the launcher builds the description, which names the widgets.
    RetroManager::RetroStartup::Prepare(RETRO_ASSETS_DIR);

    GDEEditorLaunchOptions launch;
    launch.editor.applicationName = "RetroManager";
    launch.editor.applicationTitle = "Retro Manager";
    launch.editor.rootClassName = "RetroProject";
    // No organisation: the user settings go under the application name alone.
    launch.buildTimeAssetsRoot = GD_ASSETS_ROOT;
    // The application's own assets (class icons, the window icon, the system table): "App/Assets" beside or above the
    // executable (a package carries its own copy), else the source-tree folder compiled in.
    launch.buildTimeApplicationAssetsRoot = RETRO_ASSETS_DIR;
    launch.applicationAssetsFolderName = RetroManager::RetroStartup::AssetsFolderName;
    launch.editor.application.windowIconFile = RetroManager::RetroStartup::WindowIconFile;
    // The application's command, menu and context-menu entry, installed once the editor exists and before a project opens.
    launch.onEditorCreated = &RetroManager::RetroStartup::OnEditorCreated;
    return GDEEditorLauncher::Run(argc, argv, launch);
}
