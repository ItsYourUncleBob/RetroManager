#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include "Data/RetroDescriptionWidgets.h"
#include "Views/RetroViewWidgets.h"

int main(int argc, char** argv)
{
    // As the program's main() does: the description side before anything builds the description, then the editor side.
    RetroManager::RetroDescriptionWidgets::Register();
    RetroManager::RetroViewWidgets::Register();

    doctest::Context context;
    context.applyCommandLine(argc, argv);
    return context.run();
}
