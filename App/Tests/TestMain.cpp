#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include "Data/RetroDescriptionWidgets.h"

int main(int argc, char** argv)
{
    // The data classes name the "RetroSystem" widget: it must be in the widget table before the description is first built.
    RetroManager::RetroDescriptionWidgets::Register();

    doctest::Context context;
    context.applyCommandLine(argc, argv);
    return context.run();
}
