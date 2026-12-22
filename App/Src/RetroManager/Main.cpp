// RetroManager: a manager for games and game media. Everything about starting an editor (command line, console, log level,
// window, project, loop, last-resort exception handler) is the library's GDEEditorLauncher; the data classes of the
// application (RetroManagerCore) register themselves when the program starts.

#include "Application/GDEEditorLauncher.h"

using namespace GenericData;

int main(int argc, char** argv)
{
    GDEEditorLaunchOptions launch;
    launch.editor.applicationName = "RetroManager";
    launch.editor.applicationTitle = "Retro Manager";
    launch.editor.rootClassName = "RetroProject";
    // No organisation: the user settings go under the application name alone.
    launch.buildTimeAssetsRoot = GD_ASSETS_ROOT;
    return GDEEditorLauncher::Run(argc, argv, launch);
}
