#include "RetroManager/RetroStartup.h"

#include <expected>

#include "Application/GDEAssetsLocator.h"
#include "Data/RetroDescriptionWidgets.h"
#include "Log.h"
#include "Systems/RetroSystemTableService.h"
#include "Views/RetroEditorExtensions.h"
#include "Views/RetroViewWidgets.h"

namespace RetroManager
{

using namespace GenericData;

void RetroStartup::Prepare(const std::filesystem::path& buildTimeAssets)
{
    RetroDescriptionWidgets::Register();
    RetroViewWidgets::Register();

    const std::filesystem::path assets = GDEAssetsLocator::FindApplicationAssets(buildTimeAssets, AssetsFolderName);
    if (assets.empty())
    {
        Log::Error() << "The application asset folder '" << AssetsFolderName << "' was not found, so the system table is empty";
        return;
    }
    const std::expected<void, Error> loaded = RetroSystemTableService::Load(assets / "Data");
    if (!loaded)
    {
        Log::Error() << "The system table could not be loaded, so the system pickers show plain text: " << loaded.error();
        return;
    }
    // No path in the message: the draw-list check records the output panel, and a recording holds no machine path.
    Log::Info() << "System table: " << RetroSystemTableService::Table().Systems().size() << " systems loaded";
}

void RetroStartup::OnEditorCreated(GDEEditorApplication& editor)
{
    RetroEditorExtensions::Install(editor);
}

} // namespace RetroManager
