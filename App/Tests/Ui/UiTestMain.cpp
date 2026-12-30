#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include <memory>

#include "Data/RetroDescriptionWidgets.h"
#include "GDFakeFileOpener.h"
#include "Views/RetroEditorExtensions.h"
#include "Views/RetroViewWidgets.h"

namespace
{
// No test may start a program: every editor the tests install gets a fake opener (the test of the real path sets the default back for itself).
std::unique_ptr<GenericData::GDFileOpener> MakeFakeOpener()
{
    return std::make_unique<GenericData::GDFakeFileOpener>();
}
} // namespace

int main(int argc, char** argv)
{
    // As the program's main() does: the description side before anything builds the description, then the editor side.
    RetroManager::RetroDescriptionWidgets::Register();
    RetroManager::RetroViewWidgets::Register();

    RetroManager::RetroEditorExtensions::SetFileOpenerFactory(&MakeFakeOpener);

    doctest::Context context;
    context.applyCommandLine(argc, argv);
    return context.run();
}
