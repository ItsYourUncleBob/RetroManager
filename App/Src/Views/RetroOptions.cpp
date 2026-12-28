#include "Views/RetroOptions.h"

#include "Application/GDEEditorApplication.h"
#include "Data/RetroApplication.h"
#include "Options/GDEOptionsStore.h"
#include "Path.h"
#include "StringUtil.h"

namespace RetroManager
{

RetroOptions::RetroOptions()
{
    // The old tool's list of companies; a stored list (even an empty one) replaces it when the settings are read.
    KeepCompaniesMutable() = BulkOptions::DefaultKeepCompanies();
}

RetroOptions::~RetroOptions() = default;

void RetroOptions::AddPage(GenericData::GDEEditorApplication& editor)
{
    if (editor.OptionsStore().Find(PageClass) == nullptr)
        editor.AddOptionsPage(PageTitle, "", PageClass);
}

std::filesystem::path RetroOptions::TopListsFolderOf(GenericData::GDEEditorApplication& editor)
{
    const RetroOptions* options = editor.OptionsStore().Get<RetroOptions>();
    if (options == nullptr)
        return {};
    const std::string_view folder = GenericData::StringUtil::Trim(options->TopListsFolder());
    return folder.empty() ? std::filesystem::path() : GenericData::Path::FromUtf8(folder);
}

bool RetroOptions::ShowMissingMediaBadgesOf(GenericData::GDEEditorApplication& editor)
{
    const RetroOptions* options = editor.OptionsStore().Get<RetroOptions>();
    return options == nullptr || options->ShowMissingMediaBadges();
}

BulkOptions RetroOptions::BulkOptionsOf(GenericData::GDEEditorApplication& editor)
{
    BulkOptions result;
    const RetroOptions* options = editor.OptionsStore().Get<RetroOptions>();
    if (options == nullptr)
        return result;
    result.lowRatedBelow = options->LowRatedBelow();
    result.keepCompanies = options->KeepCompanies();
    result.excludeUnrated = options->ExcludeUnrated();
    return result;
}

} // namespace RetroManager
